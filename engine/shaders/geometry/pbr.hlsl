#include "Ignis.hlsl"
#include "AlphaClip.hlsl"
#include "SurfaceNormal.hlsl"
#include "Shading.hlsl"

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

    SurfaceData surface;
    surface.world_pos = input.world_pos;
    surface.normal    = N;
    surface.albedo    = albedo;
    surface.emissive  = emissive;
    surface.roughness = roughness;
    surface.metallic  = metallic;
    surface.occlusion = ao;

    float3 debug_colour;
    if (material_debug_view(surface, debug_colour))
    {
        return float4(debug_colour, 1.0);
    }

    surface.roughness = filter_roughness(normalize(input.world_normal), clamp(roughness, k_min_roughness, 1.0));
    surface.metallic  = saturate(metallic);

    bool  lighting_view = g_frame.debug_mode >= DEBUG_MODE_DIRECT_DIFFUSE;
    float alpha         = lighting_view ? 1.0 : albedo_sample.a * g_material.albedo_colour.a;
    return float4(shade_surface(surface), alpha);
}
#endif
