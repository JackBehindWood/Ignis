// Stands in for a material whose shader has never compiled.
#include "Ignis.hlsl"

struct VertexIn
{
    float3 position : POSITION;
    float3 normal   : NORMAL;
    float2 uv       : TEXCOORD;
};

float4 VSMain(VertexIn input, uint instance_id : SV_InstanceID) : SV_POSITION
{
    float4x4 world = g_instances[g_visible_indices[instance_id]].world_matrix;
    return mul(g_frame.view_projection, mul(world, float4(input.position, 1.0)));
}

float4 PSMain() : SV_TARGET
{
    return float4(1.0, 0.0, 1.0, 1.0);
}
