#include "IBL.hlsl"
#include "modules/atmosphere/Atmosphere.hlsl"

struct FaceParams
{
    uint face_index;
    uint face_size;
    uint _pad0;
    uint _pad1;
};

ConstantBuffer<FaceParams> g_params      : register(b0, space7);
ConstantBuffer<Atmosphere> g_air         : register(b0, space8);
Texture2D<float4>          g_sky_view    : register(t0, space9);
RWTexture2D<float4>        g_output      : register(u1, space9);
SamplerState               g_ibl_sampler : register(s0);

[numthreads(8, 8, 1)]
void CSMain(uint3 id : SV_DispatchThreadID)
{
    float3 direction = cube_texel_to_direction(id.xy, g_params.face_index, float(g_params.face_size));
    g_output[id.xy]  = float4(sky_view_radiance(g_air, g_sky_view, g_ibl_sampler, direction), 1.0);
}
