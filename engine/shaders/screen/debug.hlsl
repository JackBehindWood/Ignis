// The screen effects' results as colours.
#include "Octahedral.hlsl"

struct DebugParams
{
    uint2 size;
    uint  mode;  // 1 to 7, as SceneView::screen_debug_mode
    uint  found; // bit 0 occlusion and bounce, 1 reflections, 2 history
    uint  scale;
    float exposure;
    uint2 offset;
};

ConstantBuffer<DebugParams> g_params : register(b0, space8);
Texture2D<float4>   g_normal : register(t0, space9);
Texture2D<float4>   g_indirect : register(t1, space9);
Texture2D<float4>   g_bent : register(t2, space9);
Texture2D<float4>   g_specular : register(t3, space9);
Texture2D<float4>   g_meta : register(t4, space9);
RWTexture2D<float4> g_out : register(u5, space9);

float3 shown(float3 light)
{
    light *= g_params.exposure;
    return pow(light / (1.0 + light), 1.0 / 2.2);
}

[numthreads(8, 8, 1)]
void CSScreenDebug(uint3 id : SV_DispatchThreadID)
{
    if (any(id.xy >= g_params.size))
    {
        return;
    }
    int3   pixel  = int3(id.xy, 0);
    float4 packed = g_normal.Load(pixel);
    float3 colour = float3(0.0, 0.0, 0.0);
    bool   traced = (g_params.found & 1) != 0 && g_bent.Load(pixel).a != 0.0;
    if (g_params.mode == 1 && traced)
    {
        colour = g_indirect.Load(pixel).aaa;
    }
    else if (g_params.mode == 2 && traced)
    {
        colour = g_bent.Load(pixel).rgb;
    }
    else if (g_params.mode == 3 && traced)
    {
        colour = shown(g_indirect.Load(pixel).rgb);
    }
    else if (g_params.mode == 4 && (g_params.found & 2) != 0)
    {
        colour = shown(g_specular.Load(pixel).rgb);
    }
    else if (g_params.mode == 5 && (g_params.found & 2) != 0)
    {
        colour = g_specular.Load(pixel).aaa;
    }
    else if (g_params.mode == 6 && (g_params.found & 4) != 0)
    {
        // Red where history has just started, green where it is full.
        float frames = g_meta.Load(int3(max(int2(id.xy) - int2(g_params.offset), 0) / int(g_params.scale), 0)).a;
        float full   = saturate((frames - 1.0) / 31.0);
        colour       = frames == 0.0 ? float3(0.0, 0.0, 0.0) : float3(1.0 - full, full, 0.0);
    }
    else if (g_params.mode == 7 && packed.a < 0.5)
    {
        // Normals on the left, roughness on the right.
        colour = id.x * 2 < g_params.size.x ? oct_decode(packed.xy) * 0.5 + 0.5 : packed.zzz;
    }
    g_out[id.xy] = float4(colour, 1.0);
}
