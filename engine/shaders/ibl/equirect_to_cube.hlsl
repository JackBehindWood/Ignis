#include <Ignis.hlsl>
#include <IBL.hlsl>
#include <Equirect.hlsl>

struct EquirectParams
{
    uint face_index;
    uint face_size;
    uint _pad[2];
};

ConstantBuffer<EquirectParams> g_params : register(b0, space8);
Texture2D<float4>              g_equirect : register(t0, space9);
RWTexture2D<float4>            g_output   : register(u1, space9);

[numthreads(8, 8, 1)]
void CSMain(uint3 id : SV_DispatchThreadID)
{
    if (id.x >= g_params.face_size || id.y >= g_params.face_size) { return; }

    float3 dir   = cube_texel_to_direction(id.xy, g_params.face_index, float(g_params.face_size));
    float2 uv = equirect_uv(dir);

    g_output[id.xy] = g_equirect.SampleLevel(g_ibl_sampler, uv, 0.0);
}
