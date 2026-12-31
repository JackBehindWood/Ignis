#include "Ignis.hlsl"
#include "AlphaClip.hlsl"
#include "SurfaceNormal.hlsl"
#include "Shading.hlsl"
#if IG_GBUFFER || IG_PREPASS
#include "GBuffer.hlsl"
#endif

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
    nointerpolation uint material : MATERIAL;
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
    o.material   = g_instances[entity_id].material_index;
    return o;
}

struct PixelIn
{
    float3 world_pos    : POSITION;
    float3 world_normal : NORMAL;
    float2 uv           : TEXCOORD;
    float4 tangent      : TANGENT;
    nointerpolation uint material : MATERIAL;
};

static const float k_min_roughness = 0.045;

#if IG_DEPTH_ONLY
void PSMain(PixelIn input, out uint coverage : SV_Coverage)
{
    g_material = g_materials[input.material];
    coverage = material_coverage(material_sample(g_material.albedo_tex, input.uv).a,
                                 input.uv);
}
#else
// The material's values as it gave them, before any clamping, and its albedo sample.
SurfaceData material_surface(PixelIn input, out float4 albedo_sample)
{
    albedo_sample = material_sample(g_material.albedo_tex, input.uv);
    float3 albedo        = albedo_sample.rgb * g_material.albedo_colour.rgb;

    float3 normal_ts = material_sample(g_material.normal_tex, input.uv).xyz * 2.0 - 1.0;

    float roughness = material_sample(g_material.roughness_tex, input.uv).g
                      * g_material.roughness_factor;
    float metallic  = material_sample(g_material.metallic_tex, input.uv).b
                      * g_material.metallic_factor;
    float ao        = material_sample(g_material.ao_tex, input.uv).r;
    float3 emissive = material_sample(g_material.emissive_tex, input.uv).rgb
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
    surface.pixel     = uint2(0, 0);
    return surface;
}

// What lighting reads. Filtering needs the vertex normal's derivatives, which only this stage has.
void finish_surface(inout SurfaceData surface, float3 vertex_normal)
{
    surface.roughness = filter_roughness(normalize(vertex_normal), clamp(surface.roughness, k_min_roughness, 1.0));
    surface.metallic  = saturate(surface.metallic);
}

#if IG_PREPASS
#if IG_MASKED
float4 PSMain(PixelIn input, out uint coverage : SV_Coverage) : SV_TARGET
#else
float4 PSMain(PixelIn input) : SV_TARGET
#endif
{
    g_material = g_materials[input.material];
    float4      albedo_sample;
    SurfaceData surface = material_surface(input, albedo_sample);
#if IG_MASKED
    coverage = material_coverage(albedo_sample.a, input.uv);
#endif
    finish_surface(surface, input.world_normal);
    return encode_normal_roughness(surface);
}
#elif IG_GBUFFER
#if IG_MASKED
GBufferOutput PSMain(PixelIn input, out uint coverage : SV_Coverage)
#else
GBufferOutput PSMain(PixelIn input)
#endif
{
    g_material = g_materials[input.material];
    float4      albedo_sample;
    SurfaceData surface = material_surface(input, albedo_sample);
#if IG_MASKED
    coverage = material_coverage(albedo_sample.a, input.uv);
#endif

    // The lighting pass adds to the colour, so only a plain frame puts emissive there.
    // The lighting pass adds what the air puts in; what it takes away from emissive is taken here.
    float3 colour = g_frame.debug_mode == DEBUG_MODE_NONE ? surface.emissive * g_frame.pre_exposure
                                                          : float3(0.0, 0.0, 0.0);
    if (any(colour > 0.0))
    {
        colour *= media_transmittance(input.world_pos);
    }
    float3 debug_colour;
    if (material_debug_view(surface, debug_colour))
    {
        colour = debug_colour;
    }
    finish_surface(surface, input.world_normal);
    return encode_gbuffer(surface, colour);
}
#else
#if IG_MASKED
float4 PSMain(PixelIn input, float4 position : SV_POSITION, out uint coverage : SV_Coverage) : SV_TARGET
#else
float4 PSMain(PixelIn input, float4 position : SV_POSITION) : SV_TARGET
#endif
{
    g_material = g_materials[input.material];
    float4      albedo_sample;
    SurfaceData surface = material_surface(input, albedo_sample);
#if IG_MASKED
    coverage = material_coverage(albedo_sample.a, input.uv);
#endif

    float3 debug_colour;
    if (material_debug_view(surface, debug_colour))
    {
        return float4(debug_colour, 1.0);
    }
    finish_surface(surface, input.world_normal);

    bool  lighting_view = g_frame.debug_mode >= DEBUG_MODE_DIRECT_DIFFUSE;
    float alpha         = lighting_view ? 1.0 : albedo_sample.a * g_material.albedo_colour.a;
    surface.pixel = uint2(position.xy);
    return float4(shade_surface(surface), alpha);
}
#endif
#endif
