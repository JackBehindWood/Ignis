// Ambient occlusion by horizon search with a visibility bitmask (Therrien 2023): each slice around the view direction
// is 32 sectors, and every sample shuts those between its front and its assumed back. Traced at half resolution, a
// different one of each pixel's four every frame, and brought back with a filter that follows depth and normal.
// Occlusion counts sectors of equal angle, which give the bent normal too. Bounced light counts a second set of equal
// cosine weight, so that what a sample sends is a count of bits: an array of weights made this pass several times dearer.
#include "Bindings.hlsl"
#include "Media.hlsl"
#include "Octahedral.hlsl"
#include "Reprojection.hlsl"
#include "ScreenNoise.hlsl"

struct AmbientParams
{
    float4x4 inverse_view_projection; // of the camera at the origin
    float4   camera_right;            // w: pixels one unit covers at view depth 1
    float4   camera_up;               // w: 1 when orthographic
    float4   camera_forward;          // w: radius in metres
    uint2    size;
    uint2    half_size;
    uint2    offset; // of the full pixel a half one traces
    uint     frame;
    float    intensity;
    uint     slices;
    uint     steps;
    uint     bounce;      // whether to gather light as well
    float    most;        // the brightest a sample may be, in scene colour
    float4x4 reprojection; // to where a sample was last frame
    float4   previous_depth_plane;
    float2   jitter_ndc;
    float    bounce_intensity;
    uint     scale; // full pixels to a traced one, each way
};

ConstantBuffer<AmbientParams> g_params : register(b0, space8);
Texture2D<float>    g_depth : register(t22, space9);
Texture2D<float4>   g_normal : register(t1, space9);
RWTexture2D<float4> g_march : register(u2, space9); // bent normal, visibility
Texture2D<float4>   g_traced : register(t3, space9);
RWTexture2D<float4> g_indirect : register(u4, space9); // bounced light, visibility
RWTexture2D<float4> g_bent : register(u5, space9);     // bent normal; alpha 0 where there is no surface
RWTexture2D<float>  g_view_depth : register(u6, space9);
Texture2D<float4>   g_colour : register(t7, space9); // last frame's lit colour, with means
Texture2D<float4>   g_velocity : register(t8, space9);
RWTexture2D<float4> g_march_bounce : register(u9, space9);
Texture2D<float4>   g_traced_bounce : register(t10, space9);

static const float k_pi = 3.14159265;

// What a surface at this pixel showed last frame; nothing where it was off screen.
float3 light_from(int2 q, float depth, float3 position, float level)
{
    float2      ndc  = (float2(q) + 0.5) / float2(g_params.size) * float2(2.0, -2.0) + float2(-1.0, 1.0);
    Reprojected then = reproject(g_params.reprojection, g_params.previous_depth_plane, position, ndc,
                                 g_params.jitter_ndc, g_velocity.Load(int3(q, 0)));
    float2      uv   = (float2(q) + 0.5) / float2(g_params.size) - then.motion;
    if (any(uv < 0.0) || any(uv >= 1.0))
    {
        return float3(0.0, 0.0, 0.0);
    }
    uint width, height, levels;
    g_colour.GetDimensions(0, width, height, levels);
    uint mip = min(uint(level), levels - 1);
    uint2 size;
    g_colour.GetDimensions(mip, size.x, size.y, levels);
    float3 light = g_colour.Load(int3(min(uint2(uv * float2(size)), size - 1), mip)).rgb;
    light        = remove_media(light, g_frame.camera_world_pos + position);
    // Held down as a whole, so a firefly keeps its hue.
    float brightest = max(light.r, max(light.g, light.b));
    return light * min(1.0, g_params.most / max(brightest, 1e-6));
}

// Relative to the camera, along the world's axes.
float3 position_of(float2 pixel, float depth)
{
    float2 ndc    = pixel / float2(g_params.size) * float2(2.0, -2.0) + float2(-1.0, 1.0);
    float4 offset = mul(g_params.inverse_view_projection, float4(ndc, depth, 1.0));
    return offset.xyz / offset.w;
}

float view_depth_of(float3 position)
{
    return dot(position, g_params.camera_forward.xyz);
}

// The surface's plane as depth alone gives it, from whichever neighbour is nearer on each axis.
float3 geometric_normal(int2 pixel, float3 P, float3 V)
{
    float3 axes[2];
    for (uint axis = 0; axis < 2; ++axis)
    {
        int2  step   = axis == 0 ? int2(1, 0) : int2(0, 1);
        int2  before = max(pixel - step, int2(0, 0));
        int2  after  = min(pixel + step, int2(g_params.size) - 1);
        float near   = g_depth.Load(int3(before, 0));
        float far    = g_depth.Load(int3(after, 0));
        float3 a     = P - position_of(float2(before) + 0.5, near);
        float3 b     = position_of(float2(after) + 0.5, far) - P;
        bool   use_a = near > 0.0 && any(before != pixel) && (far == 0.0 || all(after == pixel) || dot(a, a) < dot(b, b));
        axes[axis]   = use_a ? a : b;
    }
    float3 n      = cross(axes[0], axes[1]);
    float  length2 = dot(n, n);
    if (length2 < 1e-20)
    {
        return V;
    }
    n /= sqrt(length2);
    return dot(n, V) < 0.0 ? -n : n;
}

// The cosine weighted area of a slice from the view direction to the angle `h`, signed as `h`; `n` is the normal's.
float slice_arc(float h, float n)
{
    float area = 0.25 * (cos(n) + 2.0 * h * sin(n) - cos(2.0 * h - n));
    return h < 0.0 ? -area : area;
}

// The sectors from u.x to u.y of 0 to 1. Dithered, so intervals thinner than one count as often as they are wide.
uint sectors(float2 u, float dither)
{
    uint2 bits = uint2(u * 32.0 + dither);
    if (bits.y <= bits.x)
    {
        return 0;
    }
    uint count = bits.y - bits.x;
    return (count >= 32 ? 0xffffffffu : (1u << count) - 1u) << bits.x;
}

[numthreads(8, 8, 1)]
void CSAmbientMarch(uint3 id : SV_DispatchThreadID)
{
    if (any(id.xy >= g_params.half_size))
    {
        return;
    }
    int2  pixel = int2(min(id.xy * g_params.scale + g_params.offset, g_params.size - 1));
    float depth = g_depth.Load(int3(pixel, 0));
    float4 packed = g_normal.Load(int3(pixel, 0));
    if (depth == 0.0 || packed.a > 0.5)
    {
        g_march_bounce[id.xy] = float4(0.0, 0.0, 0.0, 0.0);
        g_march[id.xy]        = float4(0.0, 0.0, 0.0, 1.0);
        return;
    }

    float2 centre = float2(pixel) + 0.5;
    float3 P      = position_of(centre, depth);
    float3 N      = oct_decode(packed.xy);
    float3 V      = g_params.camera_up.w != 0.0 ? -g_params.camera_forward.xyz : -normalize(P);
    float3 Ng     = geometric_normal(pixel, P, V);
    float  z      = view_depth_of(P);
    // Off the surface by more than depth's rounding, so a plane does not shade itself.
    P += Ng * (0.0005 * z);

    float radius    = g_params.camera_forward.w;
    float radius_px = radius * g_params.camera_right.w / (g_params.camera_up.w != 0.0 ? 1.0 : z);
    radius_px       = min(radius_px, float(max(g_params.size.x, g_params.size.y)));
    float thickness = 0.5 + 0.01 * z;

    float2 noise    = noise_of(id.xy, g_params.frame);
    float  visible  = 0.0;
    float  possible = 0.0;
    float3 bent     = float3(0.0, 0.0, 0.0);
    float3 gathered = float3(0.0, 0.0, 0.0);
    for (uint slice = 0; slice < g_params.slices; ++slice)
    {
        float  phi = (float(slice) + noise.x) * k_pi / float(g_params.slices);
        float2 dir = float2(cos(phi), sin(phi)); // on screen, y down
        float3 along = g_params.camera_right.xyz * dir.x - g_params.camera_up.xyz * dir.y;
        float3 ortho = normalize(along - V * dot(along, V));
        float3 axis  = cross(ortho, V);
        float3 flat  = N - axis * dot(N, axis);
        float  len   = length(flat);
        float  n     = atan2(dot(flat, ortho), dot(flat, V));
        float  ng    = atan2(dot(Ng, ortho), dot(Ng, V));

        // Nothing below the surface depth shows counts for bounced light.
        float low      = max(n, ng) - 0.5 * k_pi;
        float high     = min(n, ng) + 0.5 * k_pi;
        float from_low = slice_arc(low, n);
        float span     = max(slice_arc(high, n) - from_low, 1e-5);

        uint   covered = 0;                    // sectors of equal angle that are shut
        uint   sent    = 0;                    // sectors of equal weight that have had their light
        float3 lit     = float3(0.0, 0.0, 0.0); // by the number of sectors it came through
        for (int side = -1; side <= 1; side += 2)
        {
            float3 last       = float3(0.0, 0.0, 0.0); // the sample before on this side
            float  last_front = -1.0;
            for (uint i = 0; i < g_params.steps; ++i)
            {
                // Crowded towards the contact, without leaving far emitters to chance.
                float t    = (float(i) + frac(noise.y + float(slice) * 0.618034)) / float(g_params.steps);
                float away = 1.0 + t * sqrt(t) * max(radius_px - 1.0, 0.0);
                int2  q    = int2(floor(centre + dir * (float(side) * away)));
                if (any(q < 0) || any(q >= int2(g_params.size)) || all(q == pixel))
                {
                    continue;
                }
                float d = g_depth.Load(int3(q, 0));
                if (d == 0.0)
                {
                    continue;
                }
                float3 delta    = position_of(float2(q) + 0.5, d) - P;
                float  distance = length(delta);
                // Nothing under the surface's plane can shade it. A sample is a pixel centre, not quite on the slice,
                // which at grazing angles would raise points of the plane itself into the hemisphere.
                if (distance > radius || distance < 1e-6 || dot(delta, Ng) < 0.02 * distance)
                {
                    continue;
                }
                float  front = acos(clamp(dot(delta / distance, V), -1.0, 1.0));
                float  back  = acos(clamp(dot(normalize(delta - V * thickness), V), -1.0, 1.0));
                // Two samples close together are one surface, which also covers what lies between them.
                bool   joined = last_front >= 0.0 && dot(delta - last, delta - last) < 4.0 * thickness * thickness;
                float  from   = joined ? min(front, last_front) : front;
                float  to     = joined ? max(back, last_front) : back;
                last          = delta;
                last_front    = front;
                float2 turned = float(side) * float2(from, to);
                float2 ends   = float2(min(turned.x, turned.y), max(turned.x, turned.y));
                float  dither = frac(noise.x + float(i) * 0.7548777 + float(side) * 0.25);
                covered |= sectors(saturate((ends - n + 0.5 * k_pi) / k_pi), dither);
                if (g_params.bounce == 0)
                {
                    continue;
                }
                float2 within = clamp(ends, low, high);
                float2 area   = float2(slice_arc(within.x, n), slice_arc(within.y, n)) - from_low;
                uint   mine   = sectors(saturate(area / span), dither);
                uint   fresh  = mine & ~sent;
                sent |= mine;
                // The sectors no nearer sample had are what this one sends light through, unless it faces away.
                if (fresh != 0 && dot(oct_decode(g_normal.Load(int3(q, 0)).xy), delta) < 0.0)
                {
                    lit += float(countbits(fresh)) * light_from(q, d, P + delta, log2(max(away / 16.0, 1.0)));
                }
            }
        }

        // Each angle sector's share of the cosine weighted hemisphere, turned from one to the next.
        float  all_weight  = 0.0;
        float  open_weight = 0.0;
        float3 open_dir    = float3(0.0, 0.0, 0.0);
        float  first       = n - 0.5 * k_pi + 0.5 * k_pi / 32.0;
        float2 way         = float2(cos(first), sin(first));
        float2 turn        = float2(cos(k_pi / 32.0), sin(k_pi / 32.0));
        float2 normal_way  = float2(cos(n), sin(n));
        float2 ground_way  = float2(cos(ng), sin(ng));
        for (uint k = 0; k < 32; ++k)
        {
            float weight = dot(way, ground_way) <= 0.0 ? 0.0 : max(dot(way, normal_way), 0.0) * abs(way.y);
            float open   = float((~covered >> k) & 1u);
            all_weight += weight;
            open_weight += open * weight;
            open_dir += open * weight * (V * way.x + ortho * way.y);
            way = float2(way.x * turn.x - way.y * turn.y, way.x * turn.y + way.y * turn.x);
        }
        gathered += len * lit * all_weight / 32.0;
        visible += len * open_weight;
        possible += len * all_weight;
        bent += len * open_dir;
    }

    float  visibility = possible > 0.0 ? saturate(visible / possible) : 1.0;
    float3 open       = dot(bent, bent) > 1e-12 ? normalize(bent) : N;
    g_march[id.xy]    = float4(open, visibility);
    // The sky's maps hold irradiance over pi; so does this.
    g_march_bounce[id.xy] = float4(possible > 0.0 ? gathered / possible : float3(0.0, 0.0, 0.0), 1.0);
}

[numthreads(8, 8, 1)]
void CSAmbientUpsample(uint3 id : SV_DispatchThreadID)
{
    if (any(id.xy >= g_params.size))
    {
        return;
    }
    int2  pixel  = int2(id.xy);
    float depth  = g_depth.Load(int3(pixel, 0));
    float4 packed = g_normal.Load(int3(pixel, 0));
    if (depth == 0.0 || packed.a > 0.5)
    {
        g_indirect[id.xy]   = float4(0.0, 0.0, 0.0, 1.0);
        g_bent[id.xy]       = float4(0.0, 0.0, 0.0, 0.0);
        g_view_depth[id.xy] = 0.0;
        return;
    }

    float2 centre = float2(pixel) + 0.5;
    float3 P      = position_of(centre, depth);
    float3 N      = oct_decode(packed.xy);
    float  z      = view_depth_of(P);

    // The four traced pixels around this one.
    float2 at    = float2(pixel - int2(g_params.offset)) / float(g_params.scale);
    int2   first = int2(floor(at));
    float2 f     = at - float2(first);
    float4 sum   = float4(0.0, 0.0, 0.0, 0.0);
    float  total = 0.0;
    float3 bounce = float3(0.0, 0.0, 0.0);
    for (uint i = 0; i < 4; ++i)
    {
        int2 corner = int2(i & 1, i >> 1);
        int2 half   = clamp(first + corner, int2(0, 0), int2(g_params.half_size) - 1);
        int2 source = int2(min(uint2(half) * g_params.scale + g_params.offset, g_params.size - 1));
        float  d     = g_depth.Load(int3(source, 0));
        float4 other = g_normal.Load(int3(source, 0));
        if (d == 0.0 || other.a > 0.5)
        {
            continue;
        }
        float2 bilinear = lerp(1.0 - f, f, float2(corner));
        // Distance from this pixel's plane, which grazing surfaces pass where a depth difference would not.
        float  off      = abs(dot(position_of(float2(source) + 0.5, d) - P, N)) / (0.01 * z);
        float  facing   = pow(saturate(dot(oct_decode(other.xy), N)), 8.0);
        float  weight   = (bilinear.x * bilinear.y + 0.001) * exp(-off) * facing;
        float4 traced   = g_traced.Load(int3(half, 0));
        sum += weight * traced;
        if (g_params.bounce != 0)
        {
            bounce += weight * g_traced_bounce.Load(int3(half, 0)).rgb;
        }
        total += weight;
    }

    float  visibility = 1.0;
    float3 open       = N;
    if (total > 1e-6)
    {
        visibility = sum.a / total;
        open       = dot(sum.xyz, sum.xyz) > 1e-12 ? normalize(sum.xyz) : N;
        bounce /= total;
    }
    g_indirect[id.xy]   = float4(bounce * g_params.bounce_intensity, lerp(1.0, visibility, g_params.intensity));
    g_bent[id.xy]       = float4(open * 0.5 + 0.5, 1.0);
    g_view_depth[id.xy] = z;
}
