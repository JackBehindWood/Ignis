// The filter for signals traced sparsely: each frame's samples are accumulated where their surface was, clamped to a
// short history so changes are not trailed, and blurred by less the longer they have gathered. The blurred result is
// next frame's history (recurrent blur, as NVIDIA ReBLUR).
#include "Octahedral.hlsl"
#include "Reprojection.hlsl"

struct DenoiseParams
{
    float4x4 inverse_view_projection; // jittered, of the camera at the origin
    float4x4 reprojection;            // from a position relative to the camera to last frame's clip space
    float4   previous_depth_plane;    // of that position
    float4   camera_forward;
    float2   jitter_ndc;
    uint2    size;
    uint2    half_size;
    uint2    offset; // of the full pixel a half one traced
    uint     frame;
    uint     history_valid;
    uint     kind; // 0 occlusion and bounce, 1 reflections with the ray length beside them
    uint     scale; // full pixels to a traced one, each way
    float    history_scale; // the pre-exposure now over the one the history was stored at
    uint     second; // 0 when there is no bounced light, so the second signal is left alone
};

ConstantBuffer<DenoiseParams> g_params : register(b0, space8);
Texture2D<float>    g_depth : register(t0, space9);
Texture2D<float4>   g_normal : register(t1, space9);
Texture2D<float4>   g_velocity : register(t2, space9);
Texture2D<float4>   g_signal : register(t3, space9);       // this frame's samples, or the accumulated ones
Texture2D<float4>   g_fast : register(t4, space9);         // the last few frames' mean
Texture2D<float4>   g_meta : register(t5, space9);         // packed normal, view depth, frames gathered
Texture2D<float4>   g_history : register(t6, space9);
RWTexture2D<float4> g_out_signal : register(u7, space9);
RWTexture2D<float4> g_out_fast : register(u8, space9);
RWTexture2D<float4> g_out_meta : register(u9, space9);
// The bounced light, carried through every step beside the signal.
Texture2D<float4>   g_bounce : register(t10, space9);
Texture2D<float4>   g_fast_bounce : register(t11, space9);
Texture2D<float4>   g_history_bounce : register(t12, space9);
RWTexture2D<float4> g_out_bounce : register(u13, space9);
RWTexture2D<float4> g_out_fast_bounce : register(u14, space9);

static const float k_max_frames = 32.0;
// A bright thing that few rays hit needs longer. No longer than the noise takes to repeat.
static const float k_max_reflection_frames = 64.0;
// The fast history and the width of the box it holds the long one in, near NVIDIA NRD's defaults. Fewer frames or
// a narrower box mostly miss a small emitter and pull its light down.
static const float k_fast_frames        = 6.0;
static const float k_history_sigma      = 2.0;
static const float k_occlusion_frames   = 4.0; // occlusion is dense, and follows what moves with less
static const float k_occlusion_sigma    = 0.75;
static const float k_bounce_sigma       = 1.5; // tighter, so a switched off emitter is gone sooner
static const float k_blur_radius        = 8.0; // traced texels, shared among the frames gathered
static const float k_bounce_radius      = 2.0;
static const float k_reflection_radius  = 2.0; // what a rough surface keeps however many frames it has
static const float k_golden_angle = 2.39996323;

int2 source_of(uint2 half_pixel)
{
    return int2(min(half_pixel * g_params.scale + g_params.offset, g_params.size - 1));
}

float3 position_of(int2 pixel, float depth)
{
    float2 ndc    = (float2(pixel) + 0.5) / float2(g_params.size) * float2(2.0, -2.0) + float2(-1.0, 1.0);
    float4 offset = mul(g_params.inverse_view_projection, float4(ndc, depth, 1.0));
    return offset.xyz / offset.w;
}

struct History
{
    float4 signal;
    float4 fast;
    float4 bounce;
    float4 fast_bounce;
    float  frames;
    float  total; // the weight found; the values above are still to be divided by it
    bool   borrowed;
};

// Adds what the last frame's texel holds, if it shows the same surface.
void take(inout History past, int2 q, float weight, float expected, float3 N)
{
    if (weight <= 0.0 || any(q < 0) || any(q >= int2(g_params.half_size)))
    {
        return;
    }
    float4 meta = g_meta.Load(int3(q, 0));
    if (meta.a == 0.0 || abs(meta.z - expected) > 0.05 * expected || dot(oct_decode(meta.xy), N) < 0.8)
    {
        return;
    }
    past.signal += weight * g_history.Load(int3(q, 0));
    past.fast += weight * g_fast.Load(int3(q, 0));
    if (g_params.second != 0)
    {
        past.bounce += weight * g_history_bounce.Load(int3(q, 0));
        past.fast_bounce += weight * g_fast_bounce.Load(int3(q, 0));
    }
    past.frames += weight * meta.a;
    past.total += weight;
}

// The last frame's four texels around `at` that show the same surface.
History gather(float2 at, float expected, float3 N)
{
    History past = (History)0;
    int2    first = int2(floor(at));
    float2  f     = at - float2(first);
    for (uint i = 0; i < 4 && g_params.history_valid != 0; ++i)
    {
        int2  corner = int2(i & 1, i >> 1);
        float weight = (corner.x != 0 ? f.x : 1.0 - f.x) * (corner.y != 0 ? f.y : 1.0 - f.y);
        take(past, first + corner, weight, expected, N);
    }
    // At an edge the traced pixel was on the other surface last frame; this one is then in a block nearby.
    if (past.total <= 0.01 && g_params.history_valid != 0)
    {
        past = (History)0;
        for (int i = 0; i < 9; ++i)
        {
            take(past, int2(floor(at + 0.5)) + int2(i % 3, i / 3) - 1, 1.0, expected, N);
        }
        past.borrowed = true;
    }
    // Only light is stored pre-exposed: the reflections' colour, and the bounce beside the occlusion.
    if (g_params.kind == 1)
    {
        past.signal.rgb *= g_params.history_scale;
        past.fast.rgb *= g_params.history_scale;
    }
    else
    {
        past.bounce.rgb *= g_params.history_scale;
        past.fast_bounce.rgb *= g_params.history_scale;
    }
    return past;
}

[numthreads(8, 8, 1)]
void CSDenoiseTemporal(uint3 id : SV_DispatchThreadID)
{
    if (any(id.xy >= g_params.half_size))
    {
        return;
    }
    int2   pixel  = source_of(id.xy);
    float  depth  = g_depth.Load(int3(pixel, 0));
    float4 packed = g_normal.Load(int3(pixel, 0));
    float4 sample_value = g_signal.Load(int3(id.xy, 0));
    float4 sample_bounce = g_params.second != 0 ? g_bounce.Load(int3(id.xy, 0)) : float4(0.0, 0.0, 0.0, 0.0);
    if (depth == 0.0 || packed.a > 0.5)
    {
        g_out_signal[id.xy] = sample_value;
        g_out_fast[id.xy]   = sample_value;
        g_out_bounce[id.xy] = sample_bounce;
        g_out_fast_bounce[id.xy] = sample_bounce;
        g_out_meta[id.xy]   = float4(0.0, 0.0, 0.0, 0.0);
        return;
    }

    float3 P    = position_of(pixel, depth);
    float3 N    = oct_decode(packed.xy);
    float2 ndc  = (float2(pixel) + 0.5) / float2(g_params.size) * float2(2.0, -2.0) + float2(-1.0, 1.0);
    Reprojected then = reproject(g_params.reprojection, g_params.previous_depth_plane, P, ndc, g_params.jitter_ndc,
                                 g_velocity.Load(int3(pixel, 0)));

    // A history texel stands for its whole block, so a still surface reads exactly its own.
    History past = gather(float2(id.xy) - then.motion * float2(g_params.size) / float(g_params.scale), then.expected, N);
    if (g_params.kind == 1 && g_params.history_valid != 0 && sample_bounce.x > 0.0)
    {
        // A reflection moves as the point it shows would, behind the surface. Whichever history agrees better wins.
        float3 V       = -normalize(P);
        float3 virtual_point = P - V * sample_bounce.x;
        float4 before  = mul(g_params.reprojection, float4(virtual_point, 1.0));
        float2 motion  = (ndc - g_params.jitter_ndc - before.xy / before.w) * float2(0.5, -0.5);
        History other  = gather(float2(id.xy) - motion * float2(g_params.size) / float(g_params.scale), then.expected, N);
        float4 around  = float4(0.0, 0.0, 0.0, 0.0);
        for (int y = -1; y <= 1; ++y)
        {
            for (int x = -1; x <= 1; ++x)
            {
                around += g_signal.Load(int3(clamp(int2(id.xy) + int2(x, y), int2(0, 0),
                                                   int2(g_params.half_size) - 1), 0));
            }
        }
        around /= 9.0;
        if (other.total > 0.01
            && (past.total <= 0.01
                || distance(other.signal / other.total, around) < distance(past.signal / past.total, around)))
        {
            past = other;
        }
    }
    // Borrowed bounce light loses some of what the restarts put in; it starts again as before.
    if (past.borrowed && g_params.kind == 0)
    {
        past.bounce      = sample_bounce * past.total;
        past.fast_bounce = sample_bounce * past.total;
    }
    float4 signal      = past.signal;
    float4 fast        = past.fast;
    float4 bounce      = past.bounce;
    float4 fast_bounce = past.fast_bounce;
    float  frames      = past.frames;
    float  total       = past.total;

    float  gathered = 1.0;
    float4 result   = sample_value;
    float4 recent   = sample_value;
    float4 bounced  = sample_bounce;
    float4 lately   = sample_bounce;
    if (total > 0.01)
    {
        signal /= total;
        fast /= total;
        gathered = min(frames / total + 1.0, g_params.kind == 1 ? k_max_reflection_frames : k_max_frames);
        result   = lerp(signal, sample_value, 1.0 / gathered);
        float window = g_params.kind == 1 ? k_fast_frames : k_occlusion_frames;
        recent       = lerp(fast, sample_value, max(1.0 / gathered, 1.0 / window));
        bounced  = lerp(bounce / total, sample_bounce, 1.0 / gathered);
        lately   = lerp(fast_bounce / total, sample_bounce, max(1.0 / gathered, 1.0 / k_fast_frames));
    }
    g_out_signal[id.xy] = result;
    g_out_fast[id.xy]   = recent;
    g_out_bounce[id.xy] = bounced;
    g_out_fast_bounce[id.xy] = lately;
    g_out_meta[id.xy]   = float4(packed.xy, dot(P, g_params.camera_forward.xyz), gathered);
}

// How far a traced texel counts as the same surface as `P`.
float shared_surface(int2 q, float3 P, float3 N, float view_depth)
{
    if (any(q < 0) || any(q >= int2(g_params.half_size)))
    {
        return 0.0;
    }
    float4 meta = g_meta.Load(int3(q, 0));
    if (meta.a == 0.0)
    {
        return 0.0;
    }
    int2   source = source_of(uint2(q));
    float3 S      = position_of(source, g_depth.Load(int3(source, 0)));
    float  off    = abs(dot(S - P, N)) / (0.01 * view_depth);
    return exp(-off) * pow(saturate(dot(oct_decode(meta.xy), N)), 8.0);
}

[numthreads(8, 8, 1)]
void CSDenoiseSpatial(uint3 id : SV_DispatchThreadID)
{
    if (any(id.xy >= g_params.half_size))
    {
        return;
    }
    float4 centre = g_signal.Load(int3(id.xy, 0));
    float4 meta   = g_meta.Load(int3(id.xy, 0));
    float4 centre_bounce = g_params.second != 0 ? g_bounce.Load(int3(id.xy, 0)) : float4(0.0, 0.0, 0.0, 0.0);
    if (meta.a == 0.0)
    {
        g_out_signal[id.xy] = centre;
        g_out_bounce[id.xy] = centre_bounce;
        return;
    }
    int2   pixel = source_of(id.xy);
    float3 P     = position_of(pixel, g_depth.Load(int3(pixel, 0)));
    float3 N     = oct_decode(meta.xy);

    // New pixels, with little behind them, borrow widely and from more places.
    float radius = k_blur_radius / (1.0 + meta.a);
    // A mirror's reflection must not be blurred, a rough surface's hides it.
    if (g_params.kind == 1)
    {
        radius = max(radius, k_reflection_radius);
        radius *= saturate((g_normal.Load(int3(pixel, 0)).z - 0.05) / 0.3);
    }
    // Bounce light comes from few rays that hit something bright, and is smooth where it is right, so it never
    // narrows to nothing. A reflection's ray length follows the reflection.
    float bounce_radius = g_params.kind == 1 ? radius : max(radius, k_bounce_radius);
    uint  taps          = meta.a < 4.0 || g_params.kind == 0 ? 16 : 8;
    float turn          = frac(52.9829189 * frac(dot(float2(id.xy) + float(g_params.frame % 64) * 5.588238,
                                                      float2(0.06711056, 0.00583715))))
                 * 6.2831853;
    float4 sum          = centre;
    float  total        = 1.0;
    float4 bounce_sum   = centre_bounce;
    float  bounce_total = 1.0;
    for (uint i = 0; i < taps; ++i)
    {
        float  angle = turn + float(i) * k_golden_angle;
        float2 along = float2(cos(angle), sin(angle)) * sqrt((float(i) + 0.5) / float(taps));
        int2   q     = int2(floor(float2(id.xy) + 0.5 + along * radius));
        if (any(q != int2(id.xy)))
        {
            float weight = shared_surface(q, P, N, meta.z);
            if (weight > 0.0)
            {
                sum += weight * g_signal.Load(int3(q, 0));
                total += weight;
            }
        }
        q = int2(floor(float2(id.xy) + 0.5 + along * bounce_radius));
        if (g_params.second != 0 && any(q != int2(id.xy)))
        {
            float weight = shared_surface(q, P, N, meta.z);
            if (weight > 0.0)
            {
                bounce_sum += weight * g_bounce.Load(int3(q, 0));
                bounce_total += weight;
            }
        }
    }
    float4 result = sum / total;
    float4 bounced = bounce_sum / bounce_total;

    // Held near what the last few frames show around here.
    if (meta.a > k_occlusion_frames)
    {
        float4 mean   = float4(0.0, 0.0, 0.0, 0.0);
        float4 square = float4(0.0, 0.0, 0.0, 0.0);
        float  count  = 0.0;
        float4 bounce_mean   = float4(0.0, 0.0, 0.0, 0.0);
        float4 bounce_square = float4(0.0, 0.0, 0.0, 0.0);
        for (int y = -2; y <= 2; ++y)
        {
            for (int x = -2; x <= 2; ++x)
            {
                int2 q = clamp(int2(id.xy) + int2(x, y), int2(0, 0), int2(g_params.half_size) - 1);
                if (g_meta.Load(int3(q, 0)).a == 0.0)
                {
                    continue;
                }
                float4 value = g_fast.Load(int3(q, 0));
                mean += value;
                square += value * value;
                if (g_params.second != 0)
                {
                    value = g_fast_bounce.Load(int3(q, 0));
                    bounce_mean += value;
                    bounce_square += value * value;
                }
                count += 1.0;
            }
        }
        mean /= max(count, 1.0);
        float  width  = g_params.kind == 1 ? k_history_sigma : k_occlusion_sigma;
        float4 spread = width * sqrt(max(square / max(count, 1.0) - mean * mean, 0.0)) + 0.01;
        result        = clamp(result, mean - spread, mean + spread);
        bounce_mean /= max(count, 1.0);
        float4 range = k_bounce_sigma * sqrt(max(bounce_square / max(count, 1.0) - bounce_mean * bounce_mean, 0.0))
                     + 0.01 * bounce_mean;
        bounced = clamp(bounced, bounce_mean - range, bounce_mean + range);
    }
    g_out_signal[id.xy] = result;
    g_out_bounce[id.xy] = bounced;
}
