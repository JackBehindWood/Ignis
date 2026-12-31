// Sets the dirty pages of the pool to the far depth before they are drawn into.
#include "ShadowPages.hlsl"

struct ClearConstants
{
    uint2 pool_pages;
};

ConstantBuffer<ClearConstants> g_clear  : register(b0, space4);
StructuredBuffer<uint>         g_dirty  : register(t0, space5);
StructuredBuffer<uint>         g_counts : register(t0, space6);

// Six vertices a pool page; those past the dirty ones collapse to nothing.
float4 VSMain(uint id : SV_VertexID) : SV_Position
{
    uint at = id / 6u;
    if (at >= g_counts[6]) { return float4(0, 0, 0, 1); }
    uint         physical = g_dirty[at];
    static const float2 k_corners[6] = {float2(0, 0), float2(1, 0), float2(0, 1),
                                        float2(0, 1), float2(1, 0), float2(1, 1)};
    float2 place = float2(physical % g_clear.pool_pages.x, physical / g_clear.pool_pages.x);
    float2 uv    = (place + k_corners[id % 6u]) / float2(g_clear.pool_pages);
    return float4(uv.x * 2.0 - 1.0, 1.0 - uv.y * 2.0, 1.0, 1.0);
}

// Unused by the pipeline, but the shader cache builds a file's stages together.
void PSMain()
{
}
