// Temporal anti-aliasing: each frame's jittered samples are accumulated where their surface was last frame.
#pragma pack_matrix(column_major)
#include "Reprojection.hlsl"

struct TemporalParams
{
    float4x4 inverse_view_projection;  // jittered, to a position relative to the camera
    float4x4 reprojection;             // from that position to the last frame's clip space
    float4x4 previous_view_projection; // for directions, which the sky is seen in
    float4   previous_depth_plane;     // of that position
    float4   depth_plane;
    float2   size;
    float2   inverse_size;
    float2   jitter_pixels; // where this frame sampled: a pixel's sample stands this far before its centre
    float2   jitter_ndc;
    float    exposure; // as a factor
    float    history_valid;
    float    history_scale; // from the history's pre-exposure to this frame's
    float    _pad;
};
ConstantBuffer<TemporalParams> g_temporal : register(b0, space10);

Texture2D<float4> g_current       : register(t0);
Texture2D<float>  g_scene_depth   : register(t1);
Texture2D<float4> g_velocity      : register(t2); // uv motion, previous view depth, written
Texture2D<float>  g_reactive      : register(t3);
Texture2D<float4> g_history       : register(t4); // linear colour, frames accumulated
Texture2D<float>  g_history_depth : register(t5);
SamplerState      g_history_sampler : register(s0);

static const float k_floor       = 0.08; // the least a new frame weighs where the image moves
static const float k_still_floor = 0.04; // and where it does not
static const float k_max_frames  = 64.0;
static const float k_far         = 60000.0; // the view depth stored for the sky
static const float k_gamma       = 1.0; // half size of the variance box in deviations, where the image moves
static const float k_still_gamma = 2.0; // and where it does not: clipping a still image only adds noise

float4 VSMain(uint vid : SV_VertexID) : SV_POSITION
{
    float2 uv = float2((vid << 1) & 2, vid & 2);
    return float4(uv * float2(2.0, -2.0) + float2(-1.0, 1.0), 0.0, 1.0);
}

float luminance(float3 colour)
{
    return dot(colour, float3(0.2126, 0.7152, 0.0722));
}

// A NaN would stay in the history for good.
float3 sanitised(float3 colour)
{
    return select(or(isnan(colour), isinf(colour)), 0.0, clamp(colour, 0.0, 65000.0));
}

// Into exposed and tonemapped units, which the pre-exposure does not change, so the small constants here hold for any.
float3 compressed(float3 colour)
{
    float3 exposed = colour * g_temporal.exposure;
    return exposed / (1.0 + luminance(exposed));
}

float3 expanded(float3 colour)
{
    return colour / (max(1.0 - luminance(colour), 1e-4) * g_temporal.exposure);
}

float3 to_ycocg(float3 c)
{
    return float3(0.25 * c.r + 0.5 * c.g + 0.25 * c.b, 0.5 * c.r - 0.5 * c.b, -0.25 * c.r + 0.5 * c.g - 0.25 * c.b);
}

float3 from_ycocg(float3 c)
{
    return float3(c.x + c.y - c.z, c.x + c.z, c.x - c.y - c.z);
}

// Catmull-Rom in five bilinear taps, leaving out the corners: history stays sharp through resampling.
float3 sample_history(float2 uv)
{
    float2 position = uv * g_temporal.size;
    float2 centre   = floor(position - 0.5) + 0.5;
    float2 f        = position - centre;
    float2 w0       = f * (-0.5 + f * (1.0 - 0.5 * f));
    float2 w1       = 1.0 + f * f * (-2.5 + 1.5 * f);
    float2 w2       = f * (0.5 + f * (2.0 - 1.5 * f));
    float2 w3       = f * f * (-0.5 + 0.5 * f);
    float2 w12      = w1 + w2;
    float2 tc0      = (centre - 1.0) * g_temporal.inverse_size;
    float2 tc3      = (centre + 2.0) * g_temporal.inverse_size;
    float2 tc12     = (centre + w2 / w12) * g_temporal.inverse_size;

    float  weights[5] = { w12.x * w0.y, w0.x * w12.y, w12.x * w12.y, w3.x * w12.y, w12.x * w3.y };
    float2 taps[5]    = { float2(tc12.x, tc0.y), float2(tc0.x, tc12.y), float2(tc12.x, tc12.y),
                          float2(tc3.x, tc12.y), float2(tc12.x, tc3.y) };
    float3 sum   = float3(0.0, 0.0, 0.0);
    float  total = 0.0;
    for (int i = 0; i < 5; ++i)
    {
        sum += g_history.SampleLevel(g_history_sampler, taps[i], 0.0).rgb * weights[i];
        total += weights[i];
    }
    return max(sum / total, 0.0);
}

struct Output
{
    float4 colour : SV_TARGET0;
    float  depth  : SV_TARGET1;
#if IG_DEBUG_VIEW
    float4 debug : SV_TARGET2;
#endif
};

Output PSMain(float4 position : SV_POSITION)
{
    int2  pixel = int2(position.xy);
    int2  last  = int2(g_temporal.size) - 1;
    float2 uv   = position.xy * g_temporal.inverse_size;

    // The 3x3 around the pixel: its colour filtered about where the pixel's centre is, the spread of those colours,
    // and the closest surface, whose motion keeps the edges of moving things with them.
    float3 filtered = float3(0.0, 0.0, 0.0);
    float  total    = 0.0;
    float3 mean     = float3(0.0, 0.0, 0.0);
    float3 square   = float3(0.0, 0.0, 0.0);
    float  closest  = 0.0;
    int2   nearest  = pixel;
    for (int y = -1; y <= 1; ++y)
    {
        for (int x = -1; x <= 1; ++x)
        {
            int2   at     = clamp(pixel + int2(x, y), int2(0, 0), last);
            float3 colour = to_ycocg(compressed(sanitised(g_current.Load(int3(at, 0)).rgb)));
            float2 away   = float2(x, y) - g_temporal.jitter_pixels;
            float  weight = exp(-4.0 * dot(away, away));
            filtered += colour * weight;
            total += weight;
            mean += colour;
            square += colour * colour;

            float depth = g_scene_depth.Load(int3(at, 0));
            if (depth > closest)
            {
                closest = depth;
                nearest = at;
            }
        }
    }
    filtered /= total;
    mean /= 9.0;
    float3 deviation = sqrt(max(square / 9.0 - mean * mean, 0.0));

    // Where the closest surface was.
    float2 nearest_ndc = (float2(nearest) + 0.5) * g_temporal.inverse_size * float2(2.0, -2.0) + float2(-1.0, 1.0);
    float4 offset      = mul(g_temporal.inverse_view_projection, float4(nearest_ndc, closest, 1.0));
    float3 relative    = offset.xyz / offset.w;
    bool   sky         = closest == 0.0;
    float2      motion;
    float       expected   = k_far;
    float       view_depth = sky ? k_far : dot(g_temporal.depth_plane, float4(relative, 1.0));
    float4      moved      = g_velocity.Load(int3(nearest, 0));
    if (sky && moved.a <= 0.5)
    {
        float4 previous = mul(g_temporal.previous_view_projection, float4(normalize(relative), 0.0));
        motion          = (nearest_ndc - g_temporal.jitter_ndc - previous.xy / previous.w) * float2(0.5, -0.5);
    }
    else
    {
        Reprojected then = reproject(g_temporal.reprojection, g_temporal.previous_depth_plane, relative, nearest_ndc,
                                     g_temporal.jitter_ndc, moved);
        motion           = then.motion;
        expected         = then.expected;
    }

    float2 history_uv = uv - motion;
    bool   usable     = g_temporal.history_valid > 0.5 && all(history_uv > 0.0) && all(history_uv < 1.0);

    // Disoccluded: everything around the old position was closer than this surface.
    bool hidden = false;
    if (usable)
    {
        float2 at       = history_uv * g_temporal.size - 0.5;
        int2   corner   = int2(floor(at));
        float  furthest = 0.0;
        for (int i = 0; i < 4; ++i)
        {
            int2 texel = clamp(corner + int2(i & 1, i >> 1), int2(0, 0), last);
            furthest   = max(furthest, g_history_depth.Load(int3(texel, 0)));
        }
        hidden = furthest < min(expected, k_far) * 0.95;
    }

    float3 result  = filtered;
    float  frames  = 0.0;
    float  clipped = 0.0;
    float  alpha   = 1.0;
    if (usable && !hidden)
    {
        float3 history = to_ycocg(compressed(sanitised(sample_history(history_uv) * g_temporal.history_scale)));
        int2   old     = clamp(int2(history_uv * g_temporal.size), int2(0, 0), last);
        frames         = g_history.Load(int3(old, 0)).a;

        float speed = length(motion * g_temporal.size);
        float still = saturate(1.0 - speed * 4.0);

        // Pulled towards the middle of what this frame could show.
        float  gamma    = lerp(k_gamma, k_still_gamma, still);
        float3 box_low  = mean - gamma * deviation;
        float3 box_high = mean + gamma * deviation;
        float3 centre   = 0.5 * (box_low + box_high);
        float3 extent   = 0.5 * (box_high - box_low) + 1e-5;
        float3 away     = history - centre;
        float3 units    = abs(away / extent);
        float  furthest = max(units.x, max(units.y, units.z));
        if (furthest > 1.0)
        {
            history = centre + away / furthest;
        }
        clipped = saturate(furthest - 1.0);

        alpha = max(1.0 / (frames + 1.0), lerp(k_floor, k_still_floor, still));
        alpha = max(alpha, saturate(speed / 40.0) * 0.3);
        alpha       = max(alpha, g_reactive.Load(int3(pixel, 0)));
        // A history at the edge of the box is about to be clipped either way: blending less keeps it from flickering.
        float margin = min(abs(box_low.x - history.x), abs(box_high.x - history.x));
        alpha *= lerp(0.5, 1.0, saturate(margin / max(0.5 * (box_high.x - box_low.x), 1e-5)));
        alpha  = max(alpha, 1.0 / (frames + 1.0));
        result = lerp(history, filtered, alpha);
    }

    Output o;
    o.colour = float4(expanded(max(from_ycocg(result), 0.0)), min(frames + 1.0, k_max_frames));
    o.depth  = view_depth;
#if IG_DEBUG_VIEW == 1
    float2 pixels = motion * g_temporal.size;
    o.debug       = float4(saturate(0.5 + pixels / 16.0), 0.5, 1.0);
#elif IG_DEBUG_VIEW == 2
    // Red: no usable history. Green: how far it was clipped. Blue: the new frame's weight.
    o.debug = float4(usable && !hidden ? 0.0 : 1.0, clipped, alpha, 1.0);
#endif
    return o;
}
