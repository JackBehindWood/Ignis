// How far moved surfaces went since the last frame, and how much blended ones should distrust it.
#include "Ignis.hlsl"
#include "AlphaClip.hlsl"

struct MotionInstance
{
    float4x4 world;
    float4x4 previous_world;
    uint     material_index;
    uint3    _pad;
};
StructuredBuffer<MotionInstance> g_motion : register(t0, space11);

struct MotionParams
{
    float4x4 previous_view_projection; // without jitter
    float4   previous_depth_plane;
};
ConstantBuffer<MotionParams> g_motion_params : register(b0, space12);

struct VertexIn
{
    float3 position : POSITION;
    float3 normal   : NORMAL;
    float2 uv       : TEXCOORD;
};

struct VertexOut
{
    float4 position : SV_POSITION;
    float4 current  : TEXCOORD1;
    float4 previous : TEXCOORD2;
    float  depth    : TEXCOORD3;
    float2 uv       : TEXCOORD;
    nointerpolation uint material : MATERIAL;
};

VertexOut VSMain(VertexIn input)
{
    float4 world    = mul(g_motion[0].world, float4(input.position, 1.0));
    float4 previous = mul(g_motion[0].previous_world, float4(input.position, 1.0));

    VertexOut o;
    o.position = mul(g_frame.view_projection, world);
    o.current  = mul(g_frame.cluster_view_projection, world);
    o.previous = mul(g_motion_params.previous_view_projection, previous);
    o.depth    = dot(g_motion_params.previous_depth_plane, previous);
    o.uv       = input.uv;
    o.material = g_motion[0].material_index;
    return o;
}

struct MotionOutput
{
    float4 velocity : SV_TARGET0; // uv motion, previous view depth, written
    float4 reactive : SV_TARGET1;
};

MotionOutput PSMain(VertexOut input)
{
    MotionOutput o;
    g_material = g_materials[input.material];
#if IG_BLENDED
    float alpha = g_material_textures[NonUniformResourceIndex(g_material.albedo_tex)].Sample(g_material_sampler, input.uv).a
                  * g_material.albedo_colour.a;
    o.velocity = float4(0.0, 0.0, 0.0, 0.0);
    o.reactive = saturate(alpha).xxxx;
#else
#if IG_MASKED
    clip_material_alpha(g_material_textures[NonUniformResourceIndex(g_material.albedo_tex)].Sample(g_material_sampler, input.uv).a, input.uv);
#endif
    float2 moved = input.current.xy / input.current.w - input.previous.xy / input.previous.w;
    o.velocity   = float4(moved * float2(0.5, -0.5), input.depth, 1.0);
    o.reactive   = float4(0.0, 0.0, 0.0, 0.0);
#endif
    return o;
}
