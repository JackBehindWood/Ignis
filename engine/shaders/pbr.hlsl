#include "Ignis.hlsl"
#include "BRDF.hlsl"
#include "Tonemap.hlsl"
#include "AlphaClip.hlsl"
#include "SurfaceNormal.hlsl"
#include "Lights.hlsl"
#include "Shadows.hlsl"

struct VertexIn
{
    float3 position : POSITION;
    float3 normal   : NORMAL;
    float2 uv       : TEXCOORD;
    float4 tangent  : TANGENT;
};

struct VertexOut
{
    float4 sv_position  : SV_POSITION;
    float3 world_pos    : POSITION;
    float3 world_normal : NORMAL;
    float2 uv           : TEXCOORD;
    float4 tangent      : TANGENT;
};

VertexOut VSMain(VertexIn input, uint instance_id : SV_InstanceID)
{
    uint     entity_id = g_visible_indices[instance_id];
    float4x4 world     = g_instances[entity_id].world_matrix;
    float3x3 world_rot = float3x3(world[0].xyz, world[1].xyz, world[2].xyz);

    float4 world_pos = mul(world, float4(input.position, 1.0));

    VertexOut o;
    o.sv_position  = mul(g_frame.view_projection, world_pos);
    o.world_pos    = world_pos.xyz;
    o.world_normal = transform_normal(world_rot, input.normal);
    o.uv           = input.uv;
    // A mirroring transform flips the bitangent along with the tangent basis.
    float side       = determinant(world_rot) < 0.0 ? -1.0 : 1.0;
    o.tangent        = float4(mul(world_rot, input.tangent.xyz), input.tangent.w * side);
    return o;
}

struct PixelIn
{
    float3 world_pos    : POSITION;
    float3 world_normal : NORMAL;
    float2 uv           : TEXCOORD;
    float4 tangent      : TANGENT;
};

static const float k_min_roughness = 0.045;

struct Lighting
{
    float3 diffuse;
    float3 specular;
};

void shade_light(inout Lighting sum, float3 radiance, float3 N, float3 V, float3 L, float3 albedo, float3 F0,
                 float metallic, float roughness)
{
    float3 H     = normalize(V + L);
    float  NdotV = max(dot(N, V), 1e-4);
    float  NdotL = saturate(dot(N, L));
    float  NdotH = saturate(dot(N, H));
    float  VdotH = saturate(dot(V, H));
    float  a2    = roughness * roughness * roughness * roughness;

    float3 F   = F_Schlick(VdotH, F0);
    float  D   = D_GGX(NdotH, a2);
    float  Vis = V_SmithGGXCorrelated(NdotV, NdotL, a2);
    float3 kD  = (1.0 - F) * (1.0 - metallic);

    sum.diffuse += kD * albedo / PI * NdotL * radiance;
    sum.specular += D * Vis * F * NdotL * radiance;
}

#if IG_DEPTH_ONLY
void PSMain(PixelIn input, out uint coverage : SV_Coverage)
{
    coverage = material_coverage(g_material_textures[g_material.albedo_tex].Sample(g_material_sampler, input.uv).a,
                                 input.uv);
}
#else
#if IG_MASKED
float4 PSMain(PixelIn input, out uint coverage : SV_Coverage) : SV_TARGET
#else
float4 PSMain(PixelIn input) : SV_TARGET
#endif
{
    float4 albedo_sample = g_material_textures[g_material.albedo_tex].Sample(
                               g_material_sampler, input.uv);
    float3 albedo        = albedo_sample.rgb * g_material.albedo_colour.rgb;

#if IG_MASKED
    coverage = material_coverage(albedo_sample.a, input.uv);
#endif

    float3 normal_ts = g_material_textures[g_material.normal_tex].Sample(
                           g_material_sampler, input.uv).xyz * 2.0 - 1.0;

    float roughness = g_material_textures[g_material.roughness_tex].Sample(
                          g_material_sampler, input.uv).g
                      * g_material.roughness_factor;
    float metallic  = g_material_textures[g_material.metallic_tex].Sample(
                          g_material_sampler, input.uv).b
                      * g_material.metallic_factor;
    float ao        = g_material_textures[g_material.ao_tex].Sample(
                          g_material_sampler, input.uv).r;
    float3 emissive = g_material_textures[g_material.emissive_tex].Sample(
                          g_material_sampler, input.uv).rgb
                      * g_material.emissive_colour.rgb
                      * g_material.emissive_intensity;

    float3 N = mapped_normal(input.world_pos, input.world_normal, input.tangent, input.uv, normal_ts,
                             g_frame.camera_world_pos);

    // Debug channel isolation — early-out before lighting
    if (g_frame.debug_mode != DEBUG_MODE_NONE && g_frame.debug_mode < DEBUG_MODE_DIRECT_DIFFUSE)
    {
        if (g_frame.debug_mode == DEBUG_MODE_ALBEDO)    return float4(linear_to_srgb(albedo), 1.0);
        if (g_frame.debug_mode == DEBUG_MODE_NORMALS)   return float4(N * 0.5 + 0.5, 1.0);
        if (g_frame.debug_mode == DEBUG_MODE_ROUGHNESS) return float4(roughness, roughness, roughness, 1.0);
        if (g_frame.debug_mode == DEBUG_MODE_METALLIC)  return float4(metallic, metallic, metallic, 1.0);
        if (g_frame.debug_mode == DEBUG_MODE_OCCLUSION) return float4(ao, ao, ao, 1.0);
        if (g_frame.debug_mode == DEBUG_MODE_EMISSIVE)  return float4(linear_to_srgb(saturate(emissive)), 1.0);
    }

    roughness = clamp(roughness, k_min_roughness, 1.0);
    metallic  = saturate(metallic);
    roughness = filter_roughness(normalize(input.world_normal), roughness);

    float3 V     = normalize(g_frame.camera_world_pos - input.world_pos);
    float3 F0    = lerp(float3(0.04, 0.04, 0.04), albedo, metallic);
    float  NdotV = saturate(dot(N, V));

    float2   brdf_s = g_brdf_lut.Sample(g_ibl_sampler, float2(NdotV, roughness)).rg;
    float3   energy = energy_compensation(F0, brdf_s);
    Lighting direct = (Lighting)0;

    for (uint i = 0; i < g_frame.num_directional_lights; ++i)
    {
        float3 L        = normalize(-g_frame.directional_lights[i].direction);
        float3 radiance = g_frame.directional_lights[i].color * g_frame.directional_lights[i].intensity
                          * directional_shadow(g_frame.directional_lights[i].shadow_index, input.world_pos, N, L);

        shade_light(direct, radiance, N, V, L, albedo, F0, metallic, roughness);
    }

    for (uint j = 0; j < g_frame.num_point_lights; ++j)
    {
        float3 to_light = g_frame.point_lights[j].position - input.world_pos;
        float  dist     = length(to_light);
        float3 L        = to_light / max(dist, 1e-4);
        float3 radiance = g_frame.point_lights[j].color * g_frame.point_lights[j].intensity
                          * distance_attenuation(dist, g_frame.point_lights[j].radius)
                          * point_shadow(g_frame.point_lights[j].shadow_index, g_frame.point_lights[j].position,
                                         input.world_pos, N, L);

        shade_light(direct, radiance, N, V, L, albedo, F0, metallic, roughness);
    }

    for (uint k = 0; k < g_frame.num_spot_lights; ++k)
    {
        SpotLight light    = g_frame.spot_lights[k];
        float3    to_light = light.position - input.world_pos;
        float     dist     = length(to_light);
        float3    L        = to_light / max(dist, 1e-4);
        float3    radiance = light.color * light.intensity * distance_attenuation(dist, light.radius)
                          * cone_attenuation(light.direction, L, light.angle_scale, light.angle_offset)
                          * local_shadow(light.shadow_index, light.position, input.world_pos, N, L);

        shade_light(direct, radiance, N, V, L, albedo, F0, metallic, roughness);
    }

    // IBL split-sum
    static const float k_max_prefilter_mip = 4.0;
    float3 F_ibl       = F_SchlickRoughness(NdotV, F0, roughness);
    float3 kD_ibl      = (1.0 - F_ibl) * (1.0 - metallic);
    float3 irradiance  = g_irradiance_cube.Sample(g_ibl_sampler, N).rgb;
    float3 diffuse_ibl = kD_ibl * albedo * irradiance;
    float3 R           = reflect(-V, N);
    float3 prefiltered = g_prefilter_cube.SampleLevel(g_ibl_sampler, R, roughness * k_max_prefilter_mip).rgb;
    float3 specular    = prefiltered * (F_ibl * brdf_s.x + brdf_s.y) * energy;
    direct.specular *= energy;
    float3 ambient     = (diffuse_ibl + specular) * ao;

    if (g_frame.debug_mode >= DEBUG_MODE_DIRECT_DIFFUSE)
    {
        if (g_frame.debug_mode == DEBUG_MODE_CASCADES)
        {
            static const float3 k_tints[5] = { float3(1, 0.3, 0.3), float3(0.3, 1, 0.3), float3(0.3, 0.3, 1),
                                               float3(1, 1, 0.3), float3(1, 1, 1) };
            float3 tint = k_tints[min(shadow_cascade(input.world_pos), 4u)];
            return float4(tint * linear_to_srgb(saturate(direct.diffuse + albedo * 0.1)), 1.0);
        }
        float3 term = direct.diffuse;
        if (g_frame.debug_mode == DEBUG_MODE_DIRECT_SPECULAR)   term = direct.specular;
        if (g_frame.debug_mode == DEBUG_MODE_INDIRECT_DIFFUSE)  term = diffuse_ibl * ao;
        if (g_frame.debug_mode == DEBUG_MODE_INDIRECT_SPECULAR) term = specular * ao;
        return float4(linear_to_srgb(aces_filmic(term * exp2(g_frame.exposure))), 1.0);
    }

    float3 color = ambient + direct.diffuse + direct.specular + emissive;
    if (g_frame.encode_output != 0)
    {
        color = linear_to_srgb(aces_filmic(color * exp2(g_frame.exposure)));
    }
    return float4(color, albedo_sample.a * g_material.albedo_colour.a);
}
#endif
