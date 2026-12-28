#pragma pack_matrix(column_major)
#include "Tonemap.hlsl"

struct TonemapParams
{
    float exposure;  // in EV
    float sharpness; // 0 to 1
};
ConstantBuffer<TonemapParams> g_params : register(b0, space3);

#if IG_SAMPLES > 1
Texture2DMS<float4> g_hdr   : register(t0);
Texture2DMS<float>  g_depth : register(t1);
#else
Texture2D<float4> g_hdr     : register(t0);
SamplerState      g_sampler : register(s0);
#endif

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

float3 develop(float3 hdr)
{
#if IG_PASSTHROUGH
    return saturate(hdr);
#else
    return aces_filmic(hdr * exp2(g_params.exposure));
#endif
}

float3 display(float3 colour)
{
#if IG_PASSTHROUGH
    return colour;
#else
    return linear_to_srgb(colour);
#endif
}

#if IG_SAMPLES > 1
struct PSOut
{
    float4 colour : SV_TARGET;
    float  depth  : SV_Depth;
};

PSOut PSMain(VSOut input)
{
    // Each sample is developed before averaging, so bright edges still blend.
    int2   pixel  = int2(input.pos.xy);
    float3 colour = float3(0.0, 0.0, 0.0);
    float  depth  = 1.0;
    for (int i = 0; i < IG_SAMPLES; ++i)
    {
        colour += develop(g_hdr.Load(pixel, i).rgb);
        // The farthest sample: overlays drawn at the pixel centre must still pass against it.
        depth = min(depth, g_depth.Load(pixel, i).r);
    }
    PSOut o;
    o.colour = float4(display(colour / IG_SAMPLES), 1.0);
    o.depth  = depth;
    return o;
}
#elif IG_SHARPEN
// Contrast adaptive: each pixel is pushed from its four neighbours, less where it already stands out.
float4 PSMain(VSOut input) : SV_TARGET
{
    uint width, height;
    g_hdr.GetDimensions(width, height);
    int2 pixel = int2(input.pos.xy);
    int2 last  = int2(width, height) - 1;

    float3 centre = develop(g_hdr.Load(int3(pixel, 0)).rgb);
    float3 n      = develop(g_hdr.Load(int3(clamp(pixel + int2(0, -1), int2(0, 0), last), 0)).rgb);
    float3 s      = develop(g_hdr.Load(int3(clamp(pixel + int2(0, 1), int2(0, 0), last), 0)).rgb);
    float3 w      = develop(g_hdr.Load(int3(clamp(pixel + int2(-1, 0), int2(0, 0), last), 0)).rgb);
    float3 e      = develop(g_hdr.Load(int3(clamp(pixel + int2(1, 0), int2(0, 0), last), 0)).rgb);
    float3 low    = min(centre, min(min(n, s), min(w, e)));
    float3 high   = max(centre, max(max(n, s), max(w, e)));

    float3 room   = sqrt(saturate(min(low, 1.0 - high) / max(high, 1e-4)));
    float3 weight = -room * lerp(0.0, 0.2, g_params.sharpness);
    float3 colour = saturate((centre + weight * (n + s + w + e)) / (1.0 + 4.0 * weight));
    return float4(display(colour), 1.0);
}
#else
float4 PSMain(VSOut input) : SV_TARGET
{
    return float4(display(develop(g_hdr.Sample(g_sampler, input.uv).rgb)), 1.0);
}
#endif
