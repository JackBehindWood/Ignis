// Sums the froxels away from the camera: what has arrived, and how much still gets through.
#include "Bindings.hlsl"
#include "modules/atmosphere/Air.hlsl"

struct FogView
{
    float4   forward;
    float4   right;
    float4   up;
    float4x4 previous_view_projection;
    float4   jitter;  // where in its froxel each sample lies
    float4   history; // x: how much of it, none without one; y: its light to this frame's exposure
};

ConstantBuffer<FogView> g_fog_view : register(b0, space8);
Texture3D<float4>       g_media    : register(t0, space9);
RWTexture3D<float4>     g_summed   : register(u1, space9);

[numthreads(8, 8, 1)]
void CSMain(uint3 id : SV_DispatchThreadID)
{
    uint width, height, slices;
    g_summed.GetDimensions(width, height, slices);
    if (id.x >= width || id.y >= height)
    {
        return;
    }

    float2 uv        = (float2(id.xy) + 0.5) / float2(width, height) / g_air.fog.volume.yz;
    float2 ndc       = uv * float2(2.0, -2.0) + float2(-1.0, 1.0);
    float  per_depth = length(g_fog_view.forward.xyz + g_fog_view.right.xyz * ndc.x + g_fog_view.up.xyz * ndc.y);
    float  start     = g_air.fog.sun_light_start.w;

    float3 light   = float3(0.0, 0.0, 0.0);
    float  through = 1.0;
    float  from    = 0.0;
    for (uint k = 0; k < slices; ++k)
    {
        float  to    = fog_slice_depth(g_air.fog, float(k + 1) / float(slices)) * per_depth;
        float  span  = max(to - max(from, start), 0.0);
        float4 media = g_media.Load(int4(id.xy, k, 0));
        float  kept  = exp(-media.a * span);
        // Constant light and extinction across a slice, integrated exactly, so no energy is made or lost.
        light += through * (media.a > 1e-6 ? media.rgb * (1.0 - kept) / media.a : media.rgb * span);
        through *= kept;
        from                      = to;
        g_summed[uint3(id.xy, k)] = float4(light, through);
    }
}
