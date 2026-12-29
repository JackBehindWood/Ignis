// Sharpens a developed linear image and encodes it: contrast adaptive, each pixel pushed from its four neighbours,
// less where it already stands out.
#pragma pack_matrix(column_major)
#include "Tonemap.hlsl"
#include "Output.hlsl"

struct OutputParams
{
    float sharpness; // 0 to 1
    float dither;    // on or off
    float lut_strength;
    float _pad;
};
ConstantBuffer<OutputParams> g_params : register(b0, space3);
Texture2D<float4> g_image : register(t0);

float4 VSMain(uint vid : SV_VertexID) : SV_POSITION
{
    float2 uv = float2((vid << 1) & 2, vid & 2);
    return float4(uv * float2(2.0, -2.0) + float2(-1.0, 1.0), 0.0, 1.0);
}

float4 PSMain(float4 position : SV_POSITION) : SV_TARGET
{
    uint width, height;
    g_image.GetDimensions(width, height);
    int2 pixel = int2(position.xy);
    int2 last  = int2(width, height) - 1;

    float3 centre = g_image.Load(int3(pixel, 0)).rgb;
    float3 n      = g_image.Load(int3(clamp(pixel + int2(0, -1), int2(0, 0), last), 0)).rgb;
    float3 s      = g_image.Load(int3(clamp(pixel + int2(0, 1), int2(0, 0), last), 0)).rgb;
    float3 w      = g_image.Load(int3(clamp(pixel + int2(-1, 0), int2(0, 0), last), 0)).rgb;
    float3 e      = g_image.Load(int3(clamp(pixel + int2(1, 0), int2(0, 0), last), 0)).rgb;
    float3 low    = min(centre, min(min(n, s), min(w, e)));
    float3 high   = max(centre, max(max(n, s), max(w, e)));

    float3 room   = sqrt(saturate(min(low, 1.0 - high) / max(high, 1e-4)));
    float3 weight = -room * lerp(0.0, 0.2, g_params.sharpness);
    float3 colour = saturate((centre + weight * (n + s + w + e)) / (1.0 + 4.0 * weight));
    return float4(encode_output(colour, position.xy, g_params.dither, g_params.lut_strength), 1.0);
}
