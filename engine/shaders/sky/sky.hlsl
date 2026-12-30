#include "Tonemap.hlsl"
#include "Fog.hlsl"

struct SkyCamera
{
    float4 right;
    float4 up;
    float4 forward;
    float4 scale;
};

ConstantBuffer<SkyCamera> g_camera : register(b0, space1);
TextureCube<float4>       g_sky     : register(t0);
TextureCube<float4>       g_irradiance : register(t1);
Texture3D<float4>          g_fog_volume : register(t2);
ConstantBuffer<Fog>       g_fog     : register(b0, space3);
SamplerState              g_sampler : register(s0);

struct VSOut
{
    float4 pos : SV_POSITION;
    float2 ndc : TEXCOORD;
};

VSOut VSMain(uint vid : SV_VertexID)
{
    float2 uv = float2((vid << 1) & 2, vid & 2);
    VSOut  o;
    o.ndc = uv * float2(2.0, -2.0) + float2(-1.0, 1.0);
    // The far plane: behind everything the depth pre-pass wrote.
    o.pos = float4(o.ndc, 0.0, 1.0);
    return o;
}

float4 PSMain(VSOut input) : SV_TARGET
{
    float3 ray       = g_camera.forward.xyz + g_camera.right.xyz * input.ndc.x + g_camera.up.xyz * input.ndc.y;
    float  per_depth = length(ray);
    float3 dir       = ray / per_depth;
    float3 colour = g_sky.SampleLevel(g_sampler, dir, 0.0).rgb * g_camera.scale.rgb;
    colour        = fog_over_sky(g_fog, colour, dir, input.ndc * float2(0.5, -0.5) + 0.5, per_depth, g_fog_volume,
                                 g_irradiance, g_sampler);
#if IG_ENCODE
    colour = linear_to_srgb(aces_filmic(colour * exp2(g_camera.right.w)));
#endif
    return float4(colour, 1.0);
}
