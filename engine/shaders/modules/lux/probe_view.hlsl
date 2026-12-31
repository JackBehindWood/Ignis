// The volumes' probes as spheres over what the rays see: each side holds the light arriving from there.
struct Volume
{
    float4 position;
    float4 rotation;
    float4 half_extents;
    uint4  counts; // and the first probe
};

struct Params
{
    float4x4 inverse_view_projection; // as ray_view.hlsl, which makes the rays
    float3   camera;
    uint     width;
    uint     height;
    uint3    pad;
};

struct Volumes
{
    uint4  count;
    Volume volumes[8];
};

struct Ray
{
    float3 origin;
    float  t_min;
    float3 direction;
    float  t_max;
};

struct Hit
{
    float  t;
    uint   instance;
    uint   primitive;
    uint   front_face;
    float2 barycentric;
    float2 pad;
};

ConstantBuffer<Params>   g_params : register(b0, space8);
StructuredBuffer<Ray>    g_rays : register(t0, space9);
StructuredBuffer<Hit>    g_hits : register(t0, space10);
RWTexture2D<float4>      g_out : register(u0, space11);
ConstantBuffer<Volumes>  g_volumes : register(b0, space12);
StructuredBuffer<float4> g_volume_data : register(t0, space13);

#define g_volume_count g_volumes.count.x
#define g_volume_list  g_volumes.volumes
#include "modules/lux/VolumeSample.hlsl"

// Walks the probe cells the ray crosses; a probe is in the middle of its cell.
void trace_probes(Volume volume, Ray ray, inout float nearest, inout float3 colour)
{
    float4 inverse = float4(-volume.rotation.xyz, volume.rotation.w);
    float3 origin  = volume_turn(inverse, ray.origin - volume.position.xyz) + volume.half_extents.xyz;
    float3 along   = volume_turn(inverse, ray.direction);
    along          = select(abs(along) < 1e-6, float3(1e-6, 1e-6, 1e-6), along);
    int3   counts  = int3(volume.counts.xyz);
    float3 cell    = 2.0 * volume.half_extents.xyz / float3(counts);
    float  radius  = 0.12 * min(cell.x, min(cell.y, cell.z));

    float3 low   = -origin / along;
    float3 high  = (2.0 * volume.half_extents.xyz - origin) / along;
    float3 first = min(low, high);
    float3 last  = max(low, high);
    float  enter = max(0.0, max(first.x, max(first.y, first.z)));
    float  leave = min(last.x, min(last.y, last.z));
    if (enter >= leave)
    {
        return;
    }
    int3   at    = clamp(int3((origin + along * (enter + 1e-4)) / cell), int3(0, 0, 0), counts - 1);
    int3   step  = int3(select(along > 0.0, 1.0, -1.0));
    float3 next  = ((float3(at) + select(along > 0.0, 1.0, 0.0)) * cell - origin) / along;
    float3 delta = cell / abs(along);
    for (uint i = 0; i < 192 && enter < min(leave, nearest); ++i)
    {
        uint   probe  = volume.counts.w + (uint(at.z) * volume.counts.y + uint(at.y)) * volume.counts.x + uint(at.x);
        uint   base   = probe * VOLUME_STRIDE;
        float3 moved  = volume_turn(inverse, g_volume_data[base].yzw);
        float3 offset = origin - (float3(at) + 0.5) * cell - moved;
        float  b      = dot(offset, along);
        float  within = b * b - dot(offset, offset) + radius * radius;
        float  t      = -b - sqrt(max(within, 0.0));
        if (within > 0.0 && t > 0.0 && t < nearest)
        {
            float3 n    = volume_turn(volume.rotation, (offset + along * t) / radius);
            nearest     = t;
            if (g_volume_data[base].x == 0.0)
            {
                colour = float3(1.0, 0.0, 1.0); // inside something
            }
            else
            {
                float3 light = volume_irradiance(base, n).rgb / 5000.0; // 5000 nits shows as half
                colour       = pow(light / (1.0 + light), 1.0 / 2.2);
            }
            return;
        }
        enter = min(next.x, min(next.y, next.z));
        if (next.x <= enter)
        {
            next.x += delta.x;
            at.x += step.x;
        }
        else if (next.y <= enter)
        {
            next.y += delta.y;
            at.y += step.y;
        }
        else
        {
            next.z += delta.z;
            at.z += step.z;
        }
        if (any(at < 0) || any(at >= counts))
        {
            return;
        }
    }
}

[numthreads(8, 8, 1)]
void CSShow(uint3 id : SV_DispatchThreadID)
{
    if (id.x >= g_params.width || id.y >= g_params.height)
    {
        return;
    }
    Ray    ray     = g_rays[id.y * g_params.width + id.x];
    Hit    hit     = g_hits[id.y * g_params.width + id.x];
    float  nearest = hit.t >= 0.0 ? hit.t : ray.t_max;
    float3 colour  = float3(0.0, 0.0, 0.0);
    if (hit.t >= 0.0)
    {
        // The scene in greys, so the probes stand out.
        float grey = frac(0.37 * float(hit.instance + 1)) * 0.15 + 0.1;
        colour     = (grey + 0.02 * float(hit.primitive & 1)).xxx;
    }
    for (uint v = 0; v < g_volume_count; ++v)
    {
        trace_probes(g_volume_list[v], ray, nearest, colour);
    }
    g_out[id.xy] = float4(colour, 1.0);
}
