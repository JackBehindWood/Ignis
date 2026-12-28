// The scene's linear image, one sample per pixel, as a display image.
#pragma pack_matrix(column_major)
#include "Tonemap.hlsl"
#include "Output.hlsl"

struct DevelopParams
{
    float exposure; // in EV
    float dither;   // on or off
    float tonemapper;
    float agx_look;
    float adapting; // the exposure is the view's buffer's, not the one above
    float pre_ev;   // what the light already carries
    float2 _pad;
};
ConstantBuffer<DevelopParams> g_params : register(b0, space3);
Texture2D<float4> g_hdr : register(t0);
StructuredBuffer<float4> g_exposure : register(t1, space11);

float4 VSMain(uint vid : SV_VertexID) : SV_POSITION
{
    float2 uv = float2((vid << 1) & 2, vid & 2);
    return float4(uv * float2(2.0, -2.0) + float2(-1.0, 1.0), 0.0, 1.0);
}

float4 PSMain(float4 position : SV_POSITION) : SV_TARGET
{
    float3 hdr = g_hdr.Load(int3(position.xy, 0)).rgb;
#if IG_PASSTHROUGH
    float3 colour = saturate(hdr);
#else
    float  ev     = g_params.adapting != 0.0 ? g_exposure[0].y - g_params.pre_ev : g_params.exposure;
    float3 colour = tonemap(hdr * exp2(ev), uint(g_params.tonemapper), uint(g_params.agx_look));
#endif
#if IG_LINEAR_OUT
    return float4(colour, 1.0);
#else
    return float4(encode_output(colour, position.xy, g_params.dither), 1.0);
#endif
}
