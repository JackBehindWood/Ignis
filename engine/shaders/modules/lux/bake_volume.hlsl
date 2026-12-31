// Lights what a volume's probes see and folds it into them. One dispatch of each kernel an iteration.
struct Volume
{
    float4 position;
    float4 rotation;
    float4 half_extents;
    uint4  counts; // and the first probe
};

struct Params
{
    Volume volumes[8];
    float4 rotation;   // of this iteration's ray directions
    uint   volume_count;
    uint   volume;     // being baked
    uint   first;      // probe of it in this batch
    uint   probes;     // in this batch
    uint   rays;       // a probe
    uint   lights;     // each ray's shadow rays
    float  blend;      // share of this iteration's estimate
    uint   pad;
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

struct Instance
{
    float4x4 world;
    uint     material;
    uint     first_index;
    int      base_vertex;
    uint     pad;
};

struct Material
{
    float4 albedo;
    float4 emissive;
    uint   albedo_tex;
    uint   normal_tex;
    uint   roughness_tex;
    uint   metallic_tex;
    uint   ao_tex;
    uint   emissive_tex;
    float  alpha_cutoff;
    float  emissive_intensity;
    float  roughness;
    float  metallic;
    float2 pad;
};

struct Light
{
    float3 position;
    float  radius;
    float3 color;
    float  intensity;
    float3 direction;
    int    shadow_index;
    float  angle_scale;
    float  angle_offset;
    float  edge_z;
    uint   type; // directional, point, spot, rect
    float  volumetric;
    float3 spare;
};

ConstantBuffer<Params>     g_params : register(b0, space8);
RWStructuredBuffer<Ray>    g_rays : register(u1, space9);
StructuredBuffer<Hit>      g_hits : register(t0, space10);
RWStructuredBuffer<Ray>    g_shadow_rays : register(u2, space11);
StructuredBuffer<Hit>      g_shadow_hits : register(t0, space12);
StructuredBuffer<float4>   g_vertices : register(t0, space13); // three a vertex, its position first
StructuredBuffer<uint>     g_indices : register(t0, space14);
StructuredBuffer<Instance> g_instances : register(t0, space15);
StructuredBuffer<Material> g_materials : register(t0, space16);
StructuredBuffer<Light>    g_lights : register(t0, space17);
RWStructuredBuffer<float4> g_radiance : register(u3, space18); // a ray: rgb, and the distance it saw
RWStructuredBuffer<float4> g_out : register(u4, space19);
StructuredBuffer<float4>   g_volume_data : register(t0, space20); // the bounce before this one

#define g_volume_count g_params.volume_count
#define g_volume_list  g_params.volumes
#include "modules/lux/VolumeSample.hlsl"
#include "Lights.hlsl"

#define SKY_DISTANCE 10000.0
#define PI           3.14159265

uint3 probe_cell(uint index, uint3 counts)
{
    return uint3(index % counts.x, (index / counts.x) % counts.y, index / (counts.x * counts.y));
}

float3 ray_direction(uint i)
{
    float z = 1.0 - (2.0 * i + 1.0) / float(g_params.rays);
    float a = i * 2.39996323; // the golden angle
    float r = sqrt(saturate(1.0 - z * z));
    return volume_turn(g_params.rotation, float3(r * cos(a), r * sin(a), z));
}

[numthreads(64, 1, 1)]
void CSGenerate(uint3 id : SV_DispatchThreadID)
{
    if (id.x >= g_params.probes * g_params.rays)
    {
        return;
    }
    Volume volume = g_params.volumes[g_params.volume];
    Ray    ray;
    uint probe = g_params.first + id.x / g_params.rays;
    ray.origin = volume_probe_position(volume, probe_cell(probe, volume.counts.xyz)) +
                 g_volume_data[(volume.counts.w + probe) * VOLUME_STRIDE].yzw;
    ray.t_min     = 0.0;
    ray.direction = ray_direction(id.x % g_params.rays);
    ray.t_max     = SKY_DISTANCE;
    g_rays[id.x]  = ray;
}

// Moves a probe that is inside something out through the nearest back face, and one that is nearly touching a surface
// away from it (RTXGI). Within its cell, so the eight around a point stay around it.
[numthreads(64, 1, 1)]
void CSRelocate(uint3 id : SV_DispatchThreadID)
{
    if (id.x >= g_params.probes)
    {
        return;
    }
    Volume volume  = g_params.volumes[g_params.volume];
    float3 cell    = 2.0 * volume.half_extents.xyz / float3(volume.counts.xyz);
    float  margin  = 0.1 * min(cell.x, min(cell.y, cell.z));
    uint   inside  = 0;
    float  back    = SKY_DISTANCE;
    float  front   = SKY_DISTANCE;
    float3 out_way = float3(0.0, 0.0, 0.0);
    float3 towards = float3(0.0, 0.0, 0.0);
    for (uint r = 0; r < g_params.rays; ++r)
    {
        Hit    hit       = g_hits[id.x * g_params.rays + r];
        float3 direction = ray_direction(r);
        if (hit.t < 0.0)
        {
            continue;
        }
        if (hit.front_face == 0)
        {
            ++inside;
            if (hit.t < back)
            {
                back    = hit.t;
                out_way = direction;
            }
        }
        else if (hit.t < front)
        {
            front   = hit.t;
            towards = direction;
        }
    }
    float3 offset = float3(0.0, 0.0, 0.0);
    if (inside * 4 > g_params.rays)
    {
        offset = out_way * (back + margin);
    }
    else if (front < margin)
    {
        offset = -towards * (margin - front);
    }
    float4 inverse = float4(-volume.rotation.xyz, volume.rotation.w);
    float3 local   = clamp(volume_turn(inverse, offset), -0.45 * cell, 0.45 * cell);
    g_out[(volume.counts.w + g_params.first + id.x) * VOLUME_STRIDE] =
        float4(1.0, volume_turn(volume.rotation, local));
}

struct Surface
{
    float3   position;
    float3   normal; // towards the ray
    Material material;
};

Surface surface_at(Ray ray, Hit hit)
{
    Instance instance = g_instances[hit.instance];
    float3   corner[3];
    for (uint k = 0; k < 3; ++k)
    {
        uint index = g_indices[instance.first_index + hit.primitive * 3 + k] + instance.base_vertex;
        corner[k]  = mul(instance.world, float4(g_vertices[index * 3].xyz, 1.0)).xyz;
    }
    Surface s;
    s.position = ray.origin + ray.direction * hit.t;
    s.normal   = normalize(cross(corner[1] - corner[0], corner[2] - corner[0]));
    s.normal   = dot(s.normal, ray.direction) > 0.0 ? -s.normal : s.normal;
    s.material = g_materials[instance.material];
    return s;
}

// Irradiance a light would give the surface unshadowed, and the way to it.
float3 light_on(Light light, Surface s, out float3 to_light, out float distance)
{
    float3 irradiance = light.color * light.intensity;
    if (light.type == 0)
    {
        to_light = -normalize(light.direction);
        distance = SKY_DISTANCE;
    }
    else
    {
        float3 offset = light.position - s.position;
        distance      = length(offset);
        to_light      = offset / max(distance, 1e-4);
        irradiance *= distance_attenuation(distance, light.radius);
        if (light.type == 2)
        {
            irradiance *= cone_attenuation(normalize(light.direction), to_light, light.angle_scale, light.angle_offset);
        }
        if (light.type == 3)
        {
            float3 half_v = float3(light.angle_scale, light.angle_offset, light.edge_z);
            irradiance *= saturate(dot(normalize(cross(light.direction, half_v)), -to_light));
        }
    }
    return irradiance * saturate(dot(s.normal, to_light));
}

[numthreads(64, 1, 1)]
void CSShadowRays(uint3 id : SV_DispatchThreadID)
{
    if (id.x >= g_params.probes * g_params.rays)
    {
        return;
    }
    Hit hit = g_hits[id.x];
    for (uint k = 0; k < g_params.lights; ++k)
    {
        Ray shadow   = (Ray)0;
        shadow.t_max = -1.0; // hits nothing
        if (hit.t >= 0.0 && hit.front_face != 0)
        {
            Surface s = surface_at(g_rays[id.x], hit);
            float3  to_light;
            float   distance;
            if (any(light_on(g_lights[k], s, to_light, distance) > 0.0))
            {
                shadow.origin    = s.position + s.normal * 0.01;
                shadow.direction = to_light;
                shadow.t_max     = distance - 0.02;
            }
        }
        g_shadow_rays[id.x * g_params.lights + k] = shadow;
    }
}

[numthreads(64, 1, 1)]
void CSShade(uint3 id : SV_DispatchThreadID)
{
    if (id.x >= g_params.probes * g_params.rays)
    {
        return;
    }
    Ray    ray    = g_rays[id.x];
    Hit    hit    = g_hits[id.x];
    float4 result = float4(0.0, 0.0, 0.0, SKY_DISTANCE);
    if (hit.t >= 0.0 && hit.front_face == 0)
    {
        result.w = -0.2 * hit.t; // from inside: nothing, and nearer than it is
    }
    else if (hit.t >= 0.0)
    {
        Surface s     = surface_at(ray, hit);
        float3  light = float3(0.0, 0.0, 0.0);
        for (uint k = 0; k < g_params.lights; ++k)
        {
            float3 to_light;
            float  distance;
            if (g_shadow_hits[id.x * g_params.lights + k].t < 0.0)
            {
                light += light_on(g_lights[k], s, to_light, distance);
            }
        }
        float  weight;
        float4 bounced = sample_volumes(s.position, s.normal, -ray.direction, weight);
        float3 albedo  = s.material.albedo.rgb * (s.material.albedo_tex != 0 ? 0.5 : 1.0) * (1.0 - s.material.metallic);
        result.rgb     = s.material.emissive.rgb * s.material.emissive_intensity +
                         albedo * (light / PI + bounced.rgb * weight);
        result.w       = hit.t;
    }
    g_radiance[id.x] = result;
}

[numthreads(64, 1, 1)]
void CSBlend(uint3 id : SV_DispatchThreadID)
{
    uint probe = id.x / VOLUME_STRIDE;
    uint texel = id.x % VOLUME_STRIDE;
    if (probe >= g_params.probes)
    {
        return;
    }
    Volume volume = g_params.volumes[g_params.volume];
    uint   at     = (volume.counts.w + g_params.first + probe) * VOLUME_STRIDE + texel;
    uint   first  = probe * g_params.rays;
    float4 value  = float4(0.0, 0.0, 0.0, 0.0);
    if (texel == 0)
    {
        uint inside = 0;
        for (uint r = 0; r < g_params.rays; ++r)
        {
            inside += g_radiance[first + r].w < 0.0 ? 1u : 0u;
        }
        value.x   = inside * 4 > g_params.rays ? 0.0 : 1.0;
        value.yzw = g_volume_data[at].yzw;
    }
    else if (texel <= 36)
    {
        uint   i = texel - 1;
        float3 n = volume_oct_direction((float2(i % IRRADIANCE_TEXELS, i / IRRADIANCE_TEXELS) + 0.5) /
                                        float(IRRADIANCE_TEXELS));
        for (uint r = 0; r < g_params.rays; ++r)
        {
            float4 seen   = g_radiance[first + r];
            float  cosine = saturate(dot(n, ray_direction(r)));
            value.rgb += seen.rgb * cosine;
            value.a += seen.w >= SKY_DISTANCE ? cosine : 0.0;
        }
        value *= 4.0 / float(g_params.rays); // over pi, from rays over the whole sphere
    }
    else
    {
        float longest = 1.5 * length(2.0 * volume.half_extents.xyz / float3(volume.counts.xyz));
        for (uint half_texel = 0; half_texel < 2; ++half_texel)
        {
            uint   i     = (texel - 37) * 2 + half_texel;
            float3 n     = volume_oct_direction((float2(i % DISTANCE_TEXELS, i / DISTANCE_TEXELS) + 0.5) /
                                                float(DISTANCE_TEXELS));
            float2 sum   = float2(0.0, 0.0);
            float  total = 0.0;
            for (uint r = 0; r < g_params.rays; ++r)
            {
                float weight   = pow(saturate(dot(n, ray_direction(r))), 50.0);
                float distance = min(abs(g_radiance[first + r].w), longest);
                sum += float2(distance, distance * distance) * weight;
                total += weight;
            }
            float2 moments = total > 1e-6 ? sum / total : float2(longest, longest * longest);
            if (half_texel == 0)
            {
                value.xy = moments;
            }
            else
            {
                value.zw = moments;
            }
        }
    }
    g_out[at] = texel == 0 ? value : lerp(g_out[at], value, g_params.blend);
}
