#pragma pack_matrix(column_major)
#include "Tonemap.hlsl"

Texture2D<float4> g_hdr     : register(t0);
SamplerState      g_sampler : register(s0);

struct VSOut
{
    float4 pos : SV_POSITION;
    float2 uv  : TEXCOORD;
};

VSOut VSMain(uint vid : SV_VertexID)
{
    float2 uv = float2((vid << 1) & 2, vid & 2);
    VSOut  o;
    o.pos = float4(uv * float2(2.0, -2.0) + float2(-1.0, 1.0), 0.0, 1.0);
    o.uv  = uv;
    return o;
}

float4 PSMain(VSOut input) : SV_TARGET
{
    float3 hdr = g_hdr.Sample(g_sampler, input.uv).rgb;
#if IG_PASSTHROUGH
    return float4(saturate(hdr), 1.0);
#else
    return float4(linear_to_srgb(aces_filmic(hdr)), 1.0);
#endif
}
