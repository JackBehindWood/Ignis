// What local probes saw along a reflected direction.
struct ProbeData
{
    float4 position_intensity;
    float4 rotation; // of the box
    float4 half_blend;
    uint4  flags; // cube, box projection
};

struct Volume
{
    float4 position;
    float4 rotation;
    float4 half_extents;
    uint4  counts; // and the first probe
};

struct ProbeSet
{
    uint4     count; // probes, volumes
    ProbeData probes[32];
    Volume    volumes[8];
};

ConstantBuffer<ProbeSet> g_probes      : register(b0, IG_WORLDLIGHT_SPACE0);
// Not space 0, which is the materials' texture table: what is in it is not bound by slot.
TextureCubeArray<float4> g_probe_cubes : register(IG_WORLDLIGHT_T0, space2);

StructuredBuffer<float4> g_volume_data : register(t0, IG_WORLDLIGHT_SPACE1);
Texture2D<float4>        g_volume_light : register(IG_WORLDLIGHT_T1, space2); // gather.hlsl
Texture2D<float4>        g_volume_guide : register(IG_WORLDLIGHT_T2, space2);

#define g_volume_count g_probes.count.y
#define g_volume_list  g_probes.volumes
#include "modules/lux/VolumeSample.hlsl"

// The environment's irradiance over pi along N, or what the volumes know in its place.
float3 world_irradiance(float3 world_pos, float3 N, float3 bent, float3 V, uint2 pixel, float3 sky)
{
    // From the half size gather where a sample of it lies on this surface. Edges and what is in front of it
    // (see through surfaces) match none, and look for themselves.
    if (g_probes.count.z != 0)
    {
        float3 P = world_pos - g_frame.camera_world_pos;
        uint2  size;
        g_volume_guide.GetDimensions(size.x, size.y);
        float2 f     = float2(pixel & 1u) * 0.5;
        float  near  = 0.02 + 0.005 * length(P);
        float4 sum   = float4(0.0, 0.0, 0.0, 0.0);
        float  total = 0.0;
        for (uint corner = 0; corner < 4; ++corner)
        {
            uint2  step  = uint2(corner & 1u, corner >> 1);
            uint2  at    = min(pixel / 2u + step, size - 1u);
            float4 guide = g_volume_guide.Load(int3(at, 0));
            if (dot(guide.xyz, N) < 0.9 || abs(dot(guide.xyz, P) - guide.w) > near)
            {
                continue;
            }
            float2 share  = select(step == 1u, f, 1.0 - f);
            float  weight = share.x * share.y + 0.01;
            sum += g_volume_light.Load(int3(at, 0)) * weight;
            total += weight;
        }
        if (total > 0.0)
        {
            sum /= total;
            return sum.rgb + sum.a * sky;
        }
    }
    float  weight;
    float4 held = sample_volumes(world_pos, bent, V, weight);
    return lerp(sky, held.rgb * g_frame.pre_exposure + held.a * sky, weight);
}

// What reaches a point in the air from around it, pre-exposed: the sky's, or what the volumes know in its place.
float3 world_light_in_air(float3 world_pos, float3 sky)
{
    float  weight;
    float4 held = volume_in_air(world_pos, weight);
    return lerp(sky, held.rgb * g_frame.pre_exposure + held.a * sky, weight);
}

float3 probe_turn(float4 q, float3 v)
{
    return v + 2.0 * cross(q.xyz, cross(q.xyz, v) + q.w * v);
}

// Radiance in scene units, and the share of the environment it takes the place of.
float4 local_reflection(float3 world_pos, float3 R, float roughness)
{
    float4 sum   = float4(0.0, 0.0, 0.0, 0.0);
    float  total = 0.0;
    for (uint i = 0; i < g_probes.count.x && total < 1.0; ++i)
    {
        ProbeData probe   = g_probes.probes[i];
        float4    inverse = float4(-probe.rotation.xyz, probe.rotation.w);
        float3    local   = probe_turn(inverse, world_pos - probe.position_intensity.xyz);
        float3    inside  = probe.half_blend.xyz - abs(local);
        float     nearest = min(inside.x, min(inside.y, inside.z));
        if (nearest <= 0.0)
        {
            continue;
        }
        float  weight    = saturate(nearest / max(probe.half_blend.w, 1e-4)) * (1.0 - total);
        float3 direction = R;
        if (probe.flags.y != 0u)
        {
            float3 along = probe_turn(inverse, R);
            float3 flat  = select(abs(along) < 1e-5, float3(1e-5, 1e-5, 1e-5), along);
            float3 walls = select(abs(along) < 1e-5, float3(1e20, 1e20, 1e20),
                                  (sign(along) * probe.half_blend.xyz - local) / flat);
            direction    = probe_turn(probe.rotation, local + along * min(walls.x, min(walls.y, walls.z)));
        }
        float4 seen = g_probe_cubes.SampleLevel(g_ibl_sampler, float4(direction, float(probe.flags.x)),
                                                roughness * 4.0);
        sum += seen * float4(probe.position_intensity.www, 1.0) * weight;
        total += weight;
    }
    return sum;
}

#ifndef IG_WORLD_LIGHT_AIR_ONLY // the rest needs a surface's shading functions
// As LuxModule::k_probe_view.
#define DEBUG_MODE_PROBES 30

// Every surface as a perfect mirror of the probes; grey where they leave the environment to show.
float4 world_light_debug(float3 world_pos, float3 N)
{
    if (g_frame.debug_mode != DEBUG_MODE_PROBES)
    {
        return float4(0.0, 0.0, 0.0, 0.0);
    }
    float3 V      = normalize(g_frame.camera_world_pos - world_pos);
    float4 seen   = local_reflection(world_pos, reflect(-V, N), 0.0);
    float3 shown  = linear_to_srgb(aces_filmic(seen.rgb * g_frame.pre_exposure * exp2(g_frame.exposure)));
    float  grey   = 0.1 + 0.2 * saturate(dot(N, V));
    return float4(shown + grey * saturate(1.0 - seen.a), 1.0);
}
#endif
