// The scene's linear image, one sample per pixel, as a display image.
#pragma pack_matrix(column_major)
#include "Tonemap.hlsl"

struct DevelopParams
{
    float exposure; // in EV
    float tonemapper;
    float agx_look;
    float adapting; // the exposure is the view's buffer's, not the one above
    float pre_ev;   // what the light already carries
    float false_colour; // the luminance view
    float2 _pad;
};
#include "Output.hlsl"
ConstantBuffer<DevelopParams> g_params : register(b0, space3);
Texture2D<float4> g_hdr : register(t0);
StructuredBuffer<float4> g_exposure : register(t1, space11);

float4 VSMain(uint vid : SV_VertexID) : SV_POSITION
{
    float2 uv = float2((vid << 1) & 2, vid & 2);
    return float4(uv * float2(2.0, -2.0) + float2(-1.0, 1.0), 0.0, 1.0);
}

// Stops from middle grey: blue below, green at it, red above.
float3 false_colour(float stops)
{
    float t = saturate(stops / 12.0 + 0.5);
    return saturate(float3(2.0 * t - 0.8, 1.0 - abs(2.0 * t - 1.0) * 1.4, 1.2 - 2.0 * t)) +
           (abs(stops) < 0.25 ? 0.35 : 0.0);
}

float4 PSMain(float4 position : SV_POSITION) : SV_TARGET
{
    float3 hdr = g_hdr.Load(int3(position.xy, 0)).rgb;
#if IG_PASSTHROUGH
    float3 colour = saturate(hdr);
#else
    uint width, height;
    g_hdr.GetDimensions(width, height);
    float2 uv      = position.xy / float2(width, height);
    hdr            = post_spread(hdr, uv);
    float  ev      = g_params.adapting != 0.0 ? g_exposure[0].y - g_params.pre_ev : g_params.exposure;
    float3 exposed = post_grade(hdr * exp2(ev), uv);
    float3 colour  = tonemap(exposed, uint(g_params.tonemapper), uint(g_params.agx_look));
    if (g_params.false_colour != 0.0)
    {
        float luminance = dot(hdr * exp2(ev), float3(0.2126, 0.7152, 0.0722));
        colour          = false_colour(log2(max(luminance, 1e-6) / 0.18));
    }
#endif
#if IG_LINEAR_OUT
    return float4(colour, 1.0);
#else
    return float4(encode_output(colour, position.xy), 1.0);
#endif
}
