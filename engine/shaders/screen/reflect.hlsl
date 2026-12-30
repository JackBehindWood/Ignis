// Screen space reflections (stochastic, Stachowiak 2015): one ray a traced pixel from the visible normals of the
// surface's lobe (bounded, Eto and Tokuyoshi 2023), marched through the depth pyramid, then shared among neighbours.
#include "Bindings.hlsl"
#include "Media.hlsl"
#include "Octahedral.hlsl"
#include "Reprojection.hlsl"
#include "ScreenNoise.hlsl"
#include "BRDF.hlsl"

struct ReflectParams
{
    float4x4 inverse_view_projection; // jittered, of the camera at the origin
    float4x4 view_projection;         // its inverse
    float4x4 reprojection;            // to where a hit was last frame
    float4   previous_depth_plane;
    float4   camera_forward; // w: 1 when orthographic
    float2   jitter_ndc;
    uint2    size;
    uint2    half_size;
    uint2    offset;
    uint     frame;
    float    intensity;
    float    max_roughness;
    float    distance;
    float    thickness;
    float    most; // the brightest a hit may be, in scene colour
    float    pixel_scale; // pixels one unit covers at view depth 1
    uint     scale; // full pixels to a traced one, each way
    uint     iterations;
    uint     reuse; // whether neighbours share their rays
};

ConstantBuffer<ReflectParams> g_params : register(b0, space8);
Texture2D<float>    g_depth : register(t22, space9);
Texture2D<float4>   g_normal : register(t1, space9);
Texture2D<float>    g_pyramid : register(t2, space9);
Texture2D<float4>   g_colour : register(t3, space9);
Texture2D<float4>   g_velocity : register(t4, space9);
RWTexture2D<float4> g_ray : register(u5, space9); // what it found, by how sure it is, and how sure
// Where a hit is, from the camera. w: 1 for a hit, -1 for a miss, 0 where no ray was traced.
RWTexture2D<float4> g_hit : register(u6, space9);
Texture2D<float4>   g_rays : register(t7, space9);
Texture2D<float4>   g_hits : register(t8, space9);
RWTexture2D<float4> g_resolved : register(u9, space9);
RWTexture2D<float4> g_length : register(u10, space9);
Texture2D<float4>   g_traced : register(t11, space9);
RWTexture2D<float4> g_specular : register(u12, space9);
RWTexture2D<float>  g_view_depth : register(u13, space9);

static const float k_min_roughness = 0.045;
static const float k_mirror        = 0.08; // below this a neighbour's ray says nothing about this lobe

int2 source_of(uint2 half_pixel)
{
    return int2(min(half_pixel * g_params.scale + g_params.offset, g_params.size - 1));
}

float3 position_of(float2 pixel, float depth)
{
    float2 ndc    = pixel / float2(g_params.size) * float2(2.0, -2.0) + float2(-1.0, 1.0);
    float4 offset = mul(g_params.inverse_view_projection, float4(ndc, depth, 1.0));
    return offset.xyz / offset.w;
}

float3 view_of(float3 P)
{
    return g_params.camera_forward.w != 0.0 ? -g_params.camera_forward.xyz : -normalize(P);
}

// A position as pixel coordinates and device depth, both of which are linear along a ray on screen.
float3 on_screen(float3 P)
{
    float4 clip = mul(g_params.view_projection, float4(P, 1.0));
    float3 ndc  = clip.xyz / clip.w;
    return float3((ndc.xy * float2(0.5, -0.5) + 0.5) * float2(g_params.size), ndc.z);
}

float view_depth_at(float2 pixel, float depth)
{
    return dot(position_of(pixel, depth), g_params.camera_forward.xyz);
}

// Steps over whatever the pyramid shows the ray is in front of, coarser while that lasts. True with the pixel hit.
bool march(float3 origin, float3 end, out float2 hit)
{
    hit            = float2(0.0, 0.0);
    float3 delta   = end - origin;
    float  longest = max(abs(delta.x), abs(delta.y));
    if (longest < 1.0)
    {
        return false;
    }
    float2 inverse = 1.0 / select(abs(delta.xy) < 1e-5, float2(1e-5, 1e-5), delta.xy);
    float  nudge   = 0.05 / longest;
    // Clear of the pixel it starts in.
    float t      = 1.5 / longest;
    int   level  = 0;
    uint  width, height, levels;
    g_pyramid.GetDimensions(0, width, height, levels);
    for (uint i = 0; i < g_params.iterations && t <= 1.0; ++i)
    {
        float2 at = origin.xy + delta.xy * t;
        if (any(at < 0.0) || any(at >= float2(g_params.size)))
        {
            return false;
        }
        uint2 size;
        uint  unused;
        g_pyramid.GetDimensions(level, size.x, size.y, unused);
        uint2  cell  = min(uint2(at) >> level, size - 1);
        float2 low   = float2(cell << level);
        float2 high  = float2((cell + 1) << level);
        float2 bound = select(delta.xy > 0.0, high, low);
        float2 to    = (bound - origin.xy) * inverse;
        // An axis the ray does not move along never ends the cell.
        to            = select(abs(delta.xy) < 1e-5, float2(2.0, 2.0), to);
        float  leave  = max(min(to.x, to.y), t);
        float  enter_z = origin.z + delta.z * t;
        float  leave_z = origin.z + delta.z * min(leave, 1.0);
        float  nearest = g_pyramid.Load(int3(cell, level));
        if (min(enter_z, leave_z) > nearest)
        {
            t     = leave + nudge;
            level = min(level + 1, int(levels) - 1);
            continue;
        }
        if (level > 0)
        {
            --level;
            continue;
        }
        // Behind this pixel's surface: a hit if not by more than it is thought thick.
        if (nearest > 0.0)
        {
            float surface = view_depth_at(at, nearest);
            float front   = view_depth_at(at, max(enter_z, leave_z));
            float back    = view_depth_at(at, max(min(enter_z, leave_z), 1e-6));
            if (back >= surface && front <= surface + g_params.thickness)
            {
                hit = at;
                return true;
            }
        }
        t = leave + nudge;
    }
    return false;
}

float3 sample_half_vector(float2 u, float3 wi, float alpha)
{
    float3 standard = normalize(float3(wi.xy * alpha, wi.z));
    float  phi      = 6.2831853 * u.x;
    float  s        = 1.0 + length(wi.xy);
    float  a2       = alpha * alpha;
    float  k        = (1.0 - a2) * s * s / (s * s + a2 * wi.z * wi.z);
    float  b        = k * standard.z;
    float  z        = (1.0 - u.y) * (1.0 + b) - b;
    float  across   = sqrt(saturate(1.0 - z * z));
    float3 m        = standard + float3(across * cos(phi), across * sin(phi), z);
    return normalize(float3(m.xy * alpha, m.z));
}

[numthreads(8, 8, 1)]
void CSReflectTrace(uint3 id : SV_DispatchThreadID)
{
    if (any(id.xy >= g_params.half_size))
    {
        return;
    }
    g_ray[id.xy] = float4(0.0, 0.0, 0.0, 0.0);
    g_hit[id.xy] = float4(0.0, 0.0, 0.0, 0.0);
    int2   pixel  = source_of(id.xy);
    float  depth  = g_depth.Load(int3(pixel, 0));
    float4 packed = g_normal.Load(int3(pixel, 0));
    if (depth == 0.0 || packed.a > 0.5 || packed.z >= g_params.max_roughness)
    {
        return;
    }

    float3 P         = position_of(float2(pixel) + 0.5, depth);
    float3 N         = oct_decode(packed.xy);
    float3 V         = view_of(P);
    float  roughness = max(packed.z, k_min_roughness);
    float  alpha     = roughness * roughness;
    float3 T         = normalize(cross(abs(N.y) < 0.9 ? float3(0.0, 1.0, 0.0) : float3(1.0, 0.0, 0.0), N));
    float3 B         = cross(N, T);
    float3 wi        = float3(dot(V, T), dot(V, B), max(dot(V, N), 1e-4));

    float2 noise = noise_of(id.xy, g_params.frame);
    float3 R     = reflect(-V, N);
    for (uint attempt = 0; attempt < 3; ++attempt)
    {
        float3 m = sample_half_vector(frac(noise + float(attempt) * float2(0.5698403, 0.7548777)), wi, alpha);
        float3 H = T * m.x + B * m.y + N * m.z;
        float3 L = reflect(-V, H);
        if (dot(L, N) > 0.0)
        {
            R = L;
            break;
        }
    }

    g_hit[id.xy] = float4(0.0, 0.0, 0.0, -1.0);

    float z = dot(P, g_params.camera_forward.xyz);
    float3 start = P + N * (0.001 * z);
    // Cut before the near plane, where the projection turns over.
    float  reach = g_params.distance;
    float  toward = dot(R, g_params.camera_forward.xyz);
    if (toward < 0.0)
    {
        reach = min(reach, 0.95 * z / -toward);
    }
    float2 hit_pixel;
    if (!march(on_screen(start), on_screen(start + R * reach), hit_pixel))
    {
        return;
    }
    int2   q         = int2(hit_pixel);
    float  hit_depth = g_depth.Load(int3(q, 0));
    float4 surface   = g_normal.Load(int3(q, 0));
    float3 H         = position_of(float2(q) + 0.5, hit_depth);
    // The back of a surface shows last frame's front of it.
    if (surface.a < 0.5 && dot(oct_decode(surface.xy), R) > 0.1)
    {
        return;
    }

    float2      ndc  = (float2(q) + 0.5) / float2(g_params.size) * float2(2.0, -2.0) + float2(-1.0, 1.0);
    Reprojected then = reproject(g_params.reprojection, g_params.previous_depth_plane, H, ndc, g_params.jitter_ndc,
                                 g_velocity.Load(int3(q, 0)));
    float2      uv   = hit_pixel / float2(g_params.size) - then.motion;
    if (any(uv < 0.0) || any(uv >= 1.0))
    {
        return;
    }

    // As wide as the lobe's cone is where it lands, so one ray stands for it.
    float length_of_ray = length(H - P);
    float spread        = alpha * length_of_ray * g_params.pixel_scale
                   / (g_params.camera_forward.w != 0.0 ? 1.0 : max(dot(H, g_params.camera_forward.xyz), 0.1));
    uint  width, height, levels;
    g_colour.GetDimensions(0, width, height, levels);
    uint  mip = min(uint(max(log2(max(spread, 1.0)), 0.0)), levels - 1);
    uint2 size;
    g_colour.GetDimensions(mip, size.x, size.y, levels);
    float3 colour    = g_colour.Load(int3(min(uint2(uv * float2(size)), size - 1), mip)).rgb;
    colour           = remove_media(colour, g_frame.camera_world_pos + H);
    float  brightest = max(colour.r, max(colour.g, colour.b));
    colour *= min(1.0, g_params.most / max(brightest, 1e-6));

    // Fading where the screen ends and the ray runs out, so neither shows as an edge.
    float2 inside     = min(uv, 1.0 - uv);
    float  confidence = smoothstep(0.0, 0.05, min(inside.x, inside.y))
                       * (1.0 - smoothstep(0.8 * g_params.distance, g_params.distance, length_of_ray));
    g_ray[id.xy] = float4(colour * confidence, confidence);
    g_hit[id.xy] = float4(H, 1.0);
}

[numthreads(8, 8, 1)]
void CSReflectResolve(uint3 id : SV_DispatchThreadID)
{
    if (any(id.xy >= g_params.half_size))
    {
        return;
    }
    int2   pixel  = source_of(id.xy);
    float  depth  = g_depth.Load(int3(pixel, 0));
    float4 packed = g_normal.Load(int3(pixel, 0));
    float4 own    = g_rays.Load(int3(id.xy, 0));
    float4 where  = g_hits.Load(int3(id.xy, 0));
    float3 P      = position_of(float2(pixel) + 0.5, depth);
    float  reach  = own.a > 0.0 ? length(where.xyz - P) : 0.0;
    g_length[id.xy]   = float4(reach, 0.0, 0.0, 0.0);
    g_resolved[id.xy] = own;
    float roughness = max(packed.z, k_min_roughness);
    if (depth == 0.0 || packed.a > 0.5 || packed.z >= g_params.max_roughness || roughness < k_mirror || g_params.reuse == 0)
    {
        return;
    }

    float3 N  = oct_decode(packed.xy);
    float  a2 = roughness * roughness * roughness * roughness;
    float  z  = dot(P, g_params.camera_forward.xyz);
    static const int2 k_neighbours[5] = { int2(0, 0), int2(2, 1), int2(-1, 2), int2(-2, -1), int2(1, -2) };
    float4 sum   = float4(0.0, 0.0, 0.0, 0.0);
    float  total = 0.0;
    float  found = 0.0; // the weight of the rays that hit something
    float  far   = 0.0;
    for (uint i = 0; i < 5; ++i)
    {
        int2 q = int2(id.xy) + k_neighbours[i];
        if (any(q < 0) || any(q >= int2(g_params.half_size)))
        {
            continue;
        }
        float4 hit = g_hits.Load(int3(q, 0));
        if (hit.w == 0.0)
        {
            continue;
        }
        // By the surface alone: a weight that saw the ray would count hits and misses unlike.
        int2   source = source_of(uint2(q));
        float4 other  = g_normal.Load(int3(source, 0));
        float3 there  = position_of(float2(source) + 0.5, g_depth.Load(int3(source, 0)));
        float  lobe   = D_GGX(saturate(dot(N, oct_decode(other.xy))), a2) / D_GGX(1.0, a2);
        float  weight = lobe * exp(-abs(dot(there - P, N)) / (0.01 * z) - abs(other.z - packed.z) * 20.0);
        float4 ray    = g_rays.Load(int3(q, 0));
        sum += weight * ray;
        total += weight;
        if (ray.a > 0.0)
        {
            far += weight * length(hit.xyz - P);
            found += weight;
        }
    }
    if (total > 1e-6)
    {
        g_resolved[id.xy] = sum / total;
        g_length[id.xy]   = float4(found > 1e-6 ? far / found : 0.0, 0.0, 0.0, 0.0);
    }
}

[numthreads(8, 8, 1)]
void CSReflectUpsample(uint3 id : SV_DispatchThreadID)
{
    if (any(id.xy >= g_params.size))
    {
        return;
    }
    int2   pixel  = int2(id.xy);
    float  depth  = g_depth.Load(int3(pixel, 0));
    float4 packed = g_normal.Load(int3(pixel, 0));
    g_specular[id.xy]   = float4(0.0, 0.0, 0.0, 0.0);
    g_view_depth[id.xy] = 0.0;
    if (depth == 0.0 || packed.a > 0.5)
    {
        return;
    }
    float3 P            = position_of(float2(pixel) + 0.5, depth);
    float3 N            = oct_decode(packed.xy);
    float  z            = dot(P, g_params.camera_forward.xyz);
    g_view_depth[id.xy] = z;
    if (packed.z >= g_params.max_roughness)
    {
        return;
    }

    float2 at    = float2(pixel - int2(g_params.offset)) / float(g_params.scale);
    int2   first = int2(floor(at));
    float2 f     = at - float2(first);
    float4 sum   = float4(0.0, 0.0, 0.0, 0.0);
    float  total = 0.0;
    for (uint i = 0; i < 4; ++i)
    {
        int2   corner = int2(i & 1, i >> 1);
        int2   half   = clamp(first + corner, int2(0, 0), int2(g_params.half_size) - 1);
        int2   source = source_of(uint2(half));
        float  d      = g_depth.Load(int3(source, 0));
        float4 other  = g_normal.Load(int3(source, 0));
        if (d == 0.0 || other.a > 0.5)
        {
            continue;
        }
        float2 bilinear = lerp(1.0 - f, f, float2(corner));
        float  off      = abs(dot(position_of(float2(source) + 0.5, d) - P, N)) / (0.01 * z);
        float  facing   = pow(saturate(dot(oct_decode(other.xy), N)), 32.0);
        float  alike    = exp(-abs(other.z - packed.z) * 20.0);
        float  weight   = (bilinear.x * bilinear.y + 0.001) * exp(-off) * facing * alike;
        sum += weight * g_traced.Load(int3(half, 0));
        total += weight;
    }
    if (total > 1e-6)
    {
        // Fading out towards the roughness where rays stop being traced.
        float fade = 1.0 - smoothstep(0.75 * g_params.max_roughness, g_params.max_roughness, packed.z);
        g_specular[id.xy] = sum / total * fade * g_params.intensity;
    }
}
