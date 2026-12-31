// The volumes' light for a quarter of the pixels, and the plane each was taken on, for the lit shader to bring up.
#include "Octahedral.hlsl"

struct Volume
{
    float4 position;
    float4 rotation;
    float4 half_extents;
    uint4  counts; // and the first probe
};

struct Params
{
    float4x4 inverse_view_projection; // with the camera at the origin
    float3   camera;
    float    pre_exposure;
    uint2    size;
    uint2    half_size;
    uint4    count; // volumes
    Volume   volumes[8];
};

ConstantBuffer<Params>   g_params : register(b0, space8);
Texture2D<float>         g_depth : register(t0, space9);
Texture2D<float4>        g_normal : register(t1, space9);
RWTexture2D<float4>      g_light : register(u2, space9); // rgb to add, and the share of the sky's to keep
RWTexture2D<float4>      g_guide : register(u3, space9); // normal, and the plane's offset from the camera
StructuredBuffer<float4> g_volume_data : register(t0, space10);

#define g_volume_count g_params.count.x
#define g_volume_list  g_params.volumes
#include "modules/lux/VolumeSample.hlsl"

[numthreads(8, 8, 1)]
void CSMain(uint3 id : SV_DispatchThreadID)
{
    if (id.x >= g_params.half_size.x || id.y >= g_params.half_size.y)
    {
        return;
    }
    uint2 pixel = min(id.xy * 2u, g_params.size - 1u);
    float depth = g_depth.Load(int3(pixel, 0));
    if (depth <= 0.0) // the sky: depth is reversed
    {
        g_light[id.xy] = float4(0.0, 0.0, 0.0, 1.0);
        g_guide[id.xy] = float4(0.0, 0.0, 0.0, 0.0);
        return;
    }
    float2 ndc    = (float2(pixel) + 0.5) / float2(g_params.size) * float2(2.0, -2.0) + float2(-1.0, 1.0);
    float4 offset = mul(g_params.inverse_view_projection, float4(ndc, depth, 1.0));
    float3 P      = offset.xyz / offset.w;
    float3 N      = oct_decode(g_normal.Load(int3(pixel, 0)).xy);
    float  weight;
    float4 held    = sample_volumes(g_params.camera + P, N, -normalize(P), weight);
    g_light[id.xy] = float4(held.rgb * g_params.pre_exposure * weight, held.a * weight + 1.0 - weight);
    g_guide[id.xy] = float4(N, dot(N, P));
}
