// Irradiance from probe volumes. The includer declares, before this:
//   g_volume_count, g_volume_list[] (Volume) and g_volume_data (StructuredBuffer<float4>).
#define VOLUME_STRIDE     135u // as ProbeVolumes.h
#define IRRADIANCE_TEXELS 6u
#define DISTANCE_TEXELS   14u

float2 volume_oct(float3 n)
{
    n /= abs(n.x) + abs(n.y) + abs(n.z);
    float2 p = n.xy;
    if (n.z < 0.0)
    {
        p = (1.0 - abs(n.yx)) * select(n.xy >= 0.0, 1.0, -1.0);
    }
    return p * 0.5 + 0.5;
}

float3 volume_oct_direction(float2 uv)
{
    float2 p = uv * 2.0 - 1.0;
    float3 n = float3(p, 1.0 - abs(p.x) - abs(p.y));
    float  t = saturate(-n.z);
    n.xy += select(n.xy >= 0.0, -t, t);
    return normalize(n);
}

float3 volume_turn(float4 q, float3 v)
{
    return v + 2.0 * cross(q.xyz, cross(q.xyz, v) + q.w * v);
}

float4 volume_irradiance(uint base, float3 n)
{
    float2 at = clamp(volume_oct(n) * IRRADIANCE_TEXELS - 0.5, 0.0, IRRADIANCE_TEXELS - 1.0);
    uint2  lo = uint2(at);
    uint2  hi = min(lo + 1u, IRRADIANCE_TEXELS - 1u);
    float2 f  = at - float2(lo);
    base += 1u;
    return lerp(lerp(g_volume_data[base + lo.y * IRRADIANCE_TEXELS + lo.x],
                     g_volume_data[base + lo.y * IRRADIANCE_TEXELS + hi.x], f.x),
                lerp(g_volume_data[base + hi.y * IRRADIANCE_TEXELS + lo.x],
                     g_volume_data[base + hi.y * IRRADIANCE_TEXELS + hi.x], f.x),
                f.y);
}

float2 volume_moment(uint base, uint2 texel)
{
    uint   i    = texel.y * DISTANCE_TEXELS + texel.x;
    float4 pair = g_volume_data[base + 37u + i / 2u];
    return (i & 1u) != 0u ? pair.zw : pair.xy;
}

float2 volume_distance(uint base, float3 n)
{
    float2 at = clamp(volume_oct(n) * DISTANCE_TEXELS - 0.5, 0.0, DISTANCE_TEXELS - 1.0);
    uint2  lo = uint2(at);
    uint2  hi = min(lo + 1u, DISTANCE_TEXELS - 1u);
    float2 f  = at - float2(lo);
    return lerp(lerp(volume_moment(base, lo), volume_moment(base, uint2(hi.x, lo.y)), f.x),
                lerp(volume_moment(base, uint2(lo.x, hi.y)), volume_moment(base, hi), f.x), f.y);
}

float3 volume_probe_position(Volume volume, uint3 probe)
{
    float3 cell = 2.0 * volume.half_extents.xyz / float3(volume.counts.xyz);
    return volume.position.xyz + volume_turn(volume.rotation, (float3(probe) + 0.5) * cell - volume.half_extents.xyz);
}

// Bounced light over pi in rgb and the share of the sky in a; `weight` is how far inside a volume the point is.
float4 sample_volumes(float3 world_pos, float3 N, float3 V, out float weight)
{
    weight = 0.0;
    for (uint v = 0; v < g_volume_count; ++v)
    {
        Volume volume  = g_volume_list[v];
        float3 counts  = float3(volume.counts.xyz);
        float3 cell    = 2.0 * volume.half_extents.xyz / counts;
        float  nearest = min(cell.x, min(cell.y, cell.z));
        float4 inverse = float4(-volume.rotation.xyz, volume.rotation.w);
        float3 local   = volume_turn(inverse, world_pos - volume.position.xyz);
        float3 outside = abs(local) - volume.half_extents.xyz;
        float  away    = max(outside.x, max(outside.y, outside.z));
        float  edge    = 0.5 * nearest;
        if (away >= edge)
        {
            continue;
        }
        // Off the surface, so that it does not shadow itself (Majercik 2021).
        float3 biased = world_pos + (0.2 * N + 0.8 * V) * (0.75 * nearest * 0.3);
        float3 grid   = (volume_turn(inverse, biased - volume.position.xyz) + volume.half_extents.xyz) / cell - 0.5;
        int3   base   = clamp(int3(floor(grid)), int3(0, 0, 0), max(int3(volume.counts.xyz) - 2, int3(0, 0, 0)));
        float3 f      = saturate(grid - float3(base));
        float4 sum    = float4(0.0, 0.0, 0.0, 0.0);
        float  total  = 0.0;
        float  reach  = 0.0;
        for (uint corner = 0; corner < 8; ++corner)
        {
            uint3 step  = uint3(corner & 1u, (corner >> 1) & 1u, corner >> 2);
            uint3 probe = min(uint3(base) + step, volume.counts.xyz - 1u);
            uint  at    = (volume.counts.w + (probe.z * volume.counts.y + probe.y) * volume.counts.x + probe.x) *
                          VOLUME_STRIDE;
            float4 state = g_volume_data[at];
            if (state.x == 0.0)
            {
                continue; // inside something
            }
            float3 position  = volume_probe_position(volume, probe) + state.yzw;
            float3 tri       = select(step == 1u, f, 1.0 - f);
            float3 to_probe  = normalize(position - world_pos);
            float  facing    = (dot(to_probe, N) + 1.0) * 0.5;
            float  w         = facing * facing + 0.2;
            float3 from      = biased - position;
            float  distance  = length(from);
            float2 moments   = volume_distance(at, from / max(distance, 1e-4));
            float  seen      = 1.0;
            if (distance > moments.x)
            {
                float variance  = abs(moments.y - moments.x * moments.x);
                float past      = distance - moments.x;
                float chebyshev = variance / (variance + past * past);
                seen            = chebyshev * chebyshev * chebyshev;
                w *= max(seen, 0.05);
            }
            reach = max(reach, seen * saturate(4.0 * dot(to_probe, N)));
            w = max(w, 1e-6);
            if (w < 0.2)
            {
                w *= w * w / (0.2 * 0.2);
            }
            w *= tri.x * tri.y * tri.z;
            sum += volume_irradiance(at, N) * w;
            total += w;
        }
        if (total > 1e-9)
        {
            // The weights are normalised, so a face no probe is before and sees would get them in full: the
            // outside of a thin wall.
            weight = (1.0 - saturate(away / edge)) * smoothstep(0.05, 0.4, reach);
            return sum / total;
        }
    }
    return float4(0.0, 0.0, 0.0, 0.0);
}

// The same for a point in the air, which has no side: the light from above and below, and the sky's share.
float4 volume_in_air(float3 world_pos, out float weight)
{
    weight = 0.0;
    for (uint v = 0; v < g_volume_count; ++v)
    {
        Volume volume  = g_volume_list[v];
        float3 cell    = 2.0 * volume.half_extents.xyz / float3(volume.counts.xyz);
        float4 inverse = float4(-volume.rotation.xyz, volume.rotation.w);
        float3 local   = volume_turn(inverse, world_pos - volume.position.xyz);
        float3 outside = abs(local) - volume.half_extents.xyz;
        float  away    = max(outside.x, max(outside.y, outside.z));
        float  edge    = 0.5 * min(cell.x, min(cell.y, cell.z));
        if (away >= edge)
        {
            continue;
        }
        float3 grid  = (local + volume.half_extents.xyz) / cell - 0.5;
        int3   base  = clamp(int3(floor(grid)), int3(0, 0, 0), max(int3(volume.counts.xyz) - 2, int3(0, 0, 0)));
        float3 f     = saturate(grid - float3(base));
        float4 sum   = float4(0.0, 0.0, 0.0, 0.0);
        float  total = 0.0;
        float  reach = 0.0;
        for (uint corner = 0; corner < 8; ++corner)
        {
            uint3  step  = uint3(corner & 1u, (corner >> 1) & 1u, corner >> 2);
            uint3  probe = min(uint3(base) + step, volume.counts.xyz - 1u);
            uint   at    = (volume.counts.w + (probe.z * volume.counts.y + probe.y) * volume.counts.x + probe.x) *
                           VOLUME_STRIDE;
            float4 state = g_volume_data[at];
            if (state.x == 0.0)
            {
                continue;
            }
            float3 from     = world_pos - (volume_probe_position(volume, probe) + state.yzw);
            float  distance = length(from);
            float2 moments  = volume_distance(at, from / max(distance, 1e-4));
            float  seen     = 1.0;
            if (distance > moments.x)
            {
                float variance  = abs(moments.y - moments.x * moments.x);
                float past      = distance - moments.x;
                float chebyshev = variance / (variance + past * past);
                seen            = chebyshev * chebyshev * chebyshev;
            }
            reach      = max(reach, seen);
            float3 tri = select(step == 1u, f, 1.0 - f);
            float  w   = max(seen, 0.05) * tri.x * tri.y * tri.z;
            sum += 0.5 * (volume_irradiance(at, float3(0.0, 1.0, 0.0)) + volume_irradiance(at, float3(0.0, -1.0, 0.0))) * w;
            total += w;
        }
        if (total > 1e-9)
        {
            weight = (1.0 - saturate(away / edge)) * smoothstep(0.05, 0.4, reach);
            return sum / total;
        }
    }
    return float4(0.0, 0.0, 0.0, 0.0);
}
