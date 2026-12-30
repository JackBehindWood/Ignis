// SMAA 1x over the linear HDR image. SMAA wants a display-like picture, so it works on a compressed copy and the
// last pass expands the blend again.
#ifndef IG_SMAA_PASS
#define IG_SMAA_PASS 0
#endif

struct SmaaParams
{
    float4 metrics;  // one over the size, then the size
    float  exposure; // as a factor
};
ConstantBuffer<SmaaParams> g_smaa : register(b0, space10);

Texture2D<float4> g_input : register(t0);
Texture2D<float4> g_second : register(t1);
Texture2D<float4> g_third : register(t2);
SamplerState      g_linear : register(s0);

#define SMAA_CUSTOM_SL
#define SMAA_RT_METRICS g_smaa.metrics
#define SMAA_PRESET_HIGH
#define SMAATexture2D(tex) Texture2D<float4> tex
#define SMAATexturePass2D(tex) tex
#define SMAASampleLevelZero(tex, coord) tex.SampleLevel(g_linear, coord, 0)
#define SMAASampleLevelZeroPoint(tex, coord) tex.Load(int3((coord) * g_smaa.metrics.zw, 0))
#define SMAASampleLevelZeroOffset(tex, coord, offset) tex.SampleLevel(g_linear, coord, 0, offset)
#define SMAASample(tex, coord) tex.SampleLevel(g_linear, coord, 0)
#define SMAASamplePoint(tex, coord) tex.Load(int3((coord) * g_smaa.metrics.zw, 0))
#define SMAASampleOffset(tex, coord, offset) tex.SampleLevel(g_linear, coord, 0, offset)
#define SMAA_FLATTEN [flatten]
#define SMAA_BRANCH [branch]
#include "modules/resolve/SMAALib.hlsl"

struct Varyings
{
    float4 position : SV_POSITION;
    float2 uv : TEXCOORD0;
};

Varyings VSMain(uint vid : SV_VertexID)
{
    Varyings o;
    o.uv       = float2((vid << 1) & 2, vid & 2);
    o.position = float4(o.uv * float2(2.0, -2.0) + float2(-1.0, 1.0), 0.0, 1.0);
    return o;
}

float4 PSMain(Varyings i) : SV_TARGET
{
#if IG_SMAA_PASS == 0
    float3 c = g_input.Load(int3(i.position.xy, 0)).rgb * g_smaa.exposure;
    return float4(sqrt(c / (1.0 + max(c.r, max(c.g, c.b)))), 1.0);
#elif IG_SMAA_PASS == 1
    float4 offset[3];
    SMAAEdgeDetectionVS(i.uv, offset);
    return float4(SMAALumaEdgeDetectionPS(i.uv, offset, g_input), 0.0, 0.0);
#elif IG_SMAA_PASS == 2
    float4 offset[3];
    float2 pixel;
    SMAABlendingWeightCalculationVS(i.uv, pixel, offset);
    return SMAABlendingWeightCalculationPS(i.uv, pixel, offset, g_input, g_second, g_third, float4(0.0, 0.0, 0.0, 0.0));
#else
    float4 offset;
    SMAANeighborhoodBlendingVS(i.uv, offset);
    float3 v = SMAANeighborhoodBlendingPS(i.uv, offset, g_input, g_second).rgb;
    float3 c = v * v;
    return float4(c / max(1.0 - max(c.r, max(c.g, c.b)), 1e-4) / g_smaa.exposure, 1.0);
#endif
}
