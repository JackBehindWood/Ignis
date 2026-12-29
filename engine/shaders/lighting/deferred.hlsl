#pragma pack_matrix(column_major)
#include "Shading.hlsl"
#include "GBuffer.hlsl"

struct DeferredParams
{
    float4x4 inverse_view_projection; // of the camera at the origin, so precision does not fall with distance
    float2   inverse_size;
    float2   _pad;
};
ConstantBuffer<DeferredParams> g_deferred : register(b0, space10);

Texture2D<float4> g_gbuffer0    : register(t7, space10);
Texture2D<float4> g_gbuffer1    : register(t8, space10);
Texture2D<float>  g_gbuffer2    : register(t9, space10);
Texture2D<float>  g_scene_depth : register(t10, space10);

float4 VSMain(uint vid : SV_VertexID) : SV_POSITION
{
    float2 uv = float2((vid << 1) & 2, vid & 2);
    return float4(uv * float2(2.0, -2.0) + float2(-1.0, 1.0), 0.0, 1.0);
}

// Added to the emissive the G-buffer pass left in scene colour.
float4 PSMain(float4 position : SV_POSITION) : SV_TARGET
{
    int3  pixel = int3(int2(position.xy), 0);
    float depth = g_scene_depth.Load(pixel);
    if (depth == 0.0)
    {
        discard;
    }
    float2 ndc    = position.xy * g_deferred.inverse_size * float2(2.0, -2.0) + float2(-1.0, 1.0);
    float4 offset = mul(g_deferred.inverse_view_projection, float4(ndc, depth, 1.0));

    // A surface whose depth is in but not its G-buffer is drawn forward.
    float4 normal_roughness = g_gbuffer1.Load(pixel);
    if (normal_roughness.a > 0.5)
    {
        discard;
    }
    SurfaceData surface = decode_gbuffer(g_gbuffer0.Load(pixel), normal_roughness, g_gbuffer2.Load(pixel),
                                         g_frame.camera_world_pos + offset.xyz / offset.w);
    surface.pixel = uint2(pixel.xy);
    return float4(shade_surface(surface), 0.0);
}
