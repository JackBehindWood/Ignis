// The scene's linear image, one sample per pixel, as a display image.
#pragma pack_matrix(column_major)
#include "Tonemap.hlsl"
#include "Grading.hlsl"

struct DevelopParams
{
    float exposure; // in EV
    float dither;   // on or off
    float tonemapper;
    float agx_look;
    float adapting; // the exposure is the view's buffer's, not the one above
    float pre_ev;   // what the light already carries
    float bloom;    // the share of the image the spread light replaces
    float vignette;
    float3 cone_scale; // white balance
    float  contrast;
    float3 lift;
    float  saturation;
    float3 gamma;
    float  lut_strength;
    float3 gain;
    float  shown; // a debug view: 1 the spread light alone, 2 luminance in false colour
};
#include "Output.hlsl"
ConstantBuffer<DevelopParams> g_params : register(b0, space3);
Texture2D<float4> g_hdr : register(t0);
StructuredBuffer<float4> g_exposure : register(t1, space11);
Texture2D<float4> g_bloom : register(t2); // at half size; the image itself when there is none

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
    if (g_params.bloom > 0.0 || g_params.shown == 1.0)
    {
        uint width, height;
        g_hdr.GetDimensions(width, height);
        float2 uv = position.xy / float2(width, height);
        float3 spread = g_bloom.SampleLevel(g_post_sampler, uv, 0.0).rgb;
        hdr           = g_params.shown == 1.0 ? spread : lerp(hdr, spread, g_params.bloom);
    }
    float  ev     = g_params.adapting != 0.0 ? g_exposure[0].y - g_params.pre_ev : g_params.exposure;
    uint width, height;
    g_hdr.GetDimensions(width, height);
    float3 exposed = hdr * exp2(ev) * vignette(position.xy / float2(width, height), g_params.vignette);
    exposed        = grade(exposed, g_params.cone_scale, g_params.contrast, g_params.saturation, g_params.lift,
                           g_params.gamma, g_params.gain);
    float3 colour = tonemap(exposed, uint(g_params.tonemapper), uint(g_params.agx_look));
    if (g_params.shown == 1.0)
    {
        colour = tonemap(hdr * exp2(ev), uint(g_params.tonemapper), uint(g_params.agx_look));
    }
    else if (g_params.shown == 2.0)
    {
        float luminance = dot(hdr * exp2(ev), float3(0.2126, 0.7152, 0.0722));
        colour          = false_colour(log2(max(luminance, 1e-6) / 0.18));
    }
#endif
#if IG_LINEAR_OUT
    return float4(colour, 1.0);
#else
    return float4(encode_output(colour, position.xy, g_params.dither, g_params.lut_strength), 1.0);
#endif
}
