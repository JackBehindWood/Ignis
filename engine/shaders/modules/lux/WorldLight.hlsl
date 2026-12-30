// What local probes saw along a reflected direction.
struct ProbeData
{
    float4 position_intensity;
    float4 rotation; // of the box
    float4 half_blend;
    uint4  flags; // cube, box projection
};

struct ProbeSet
{
    uint4     count;
    ProbeData probes[32];
};

ConstantBuffer<ProbeSet> g_probes      : register(b0, IG_WORLDLIGHT_SPACE0);
// Not space 0, which is the materials' texture table: what is in it is not bound by slot.
TextureCubeArray<float4> g_probe_cubes : register(IG_WORLDLIGHT_T0, space2);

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
