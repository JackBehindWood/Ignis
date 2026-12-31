#include "Ignis.hlsl"
#include "AlphaClip.hlsl"

struct VertexIn
{
    float3 position : POSITION;
    float3 normal   : NORMAL;
    float2 uv       : TEXCOORD;
};

struct VertexOut
{
    float4 position : SV_POSITION;
    float2 uv       : TEXCOORD;
    nointerpolation uint material : MATERIAL;
};

VertexOut VSMain(VertexIn input, uint instance_id : SV_InstanceID)
{
    VertexOut o;
    o.position = mul(g_frame.view_projection, mul(g_instances[instance_id].world_matrix, float4(input.position, 1.0)));
    o.uv       = input.uv;
    o.material = g_instances[instance_id].material_index;
    return o;
}

float4 PSMain(VertexOut input) : SV_TARGET
{
#if IG_MASKED
    g_material = g_materials[input.material];
    clip_material_alpha(g_material_textures[NonUniformResourceIndex(g_material.albedo_tex)].Sample(g_material_sampler, input.uv).a,
                        input.uv);
#endif
    return float4(1.0, 0.0, 0.0, 1.0);
}
