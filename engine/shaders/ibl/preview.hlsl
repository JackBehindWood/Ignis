#include <Tonemap.hlsl>

struct PreviewParams
{
    float mip;
    float exposure;
    float2 _pad;
};

ConstantBuffer<PreviewParams> g_params  : register(b0, space1);
TextureCube<float4>           g_cube    : register(t0);
SamplerState                  g_ibl_sampler : register(s0);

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

// Equirectangular view of the cube, laid out like the .hdr it was baked from.
float4 PSMain(VSOut input) : SV_TARGET
{
    static const float k_pi = 3.14159265;
    float  phi       = (input.uv.x - 0.5) * 2.0 * k_pi;
    float  elevation = (0.5 - input.uv.y) * k_pi;
    float3 dir       = float3(cos(elevation) * cos(phi), sin(elevation), cos(elevation) * sin(phi));
    float3 colour    = g_cube.SampleLevel(g_ibl_sampler, dir, g_params.mip).rgb * g_params.exposure;
    return float4(linear_to_srgb(aces_filmic(colour)), 1.0);
}
