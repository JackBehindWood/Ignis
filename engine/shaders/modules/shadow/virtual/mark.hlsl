// Marks the pages the screen needs, from depth at half size.
#pragma pack_matrix(column_major)
#include "Bindings.hlsl"
#include "Lights.hlsl"
#include "ShadowPages.hlsl"

struct MarkConstants
{
    float4x4 inverse_view_projection;
    float2   depth_size;
    uint2    half_size;
    float    pixel_size;  // world size of a pixel at depth one
    uint     sun_levels;  // 0 without a shadowed sun
    uint2    _pad;
};

ConstantBuffer<MarkConstants> g_mark      : register(b0, space4);
Texture2D<float>              g_depth     : register(t0, space5);
StructuredBuffer<VirtualMap>  g_maps      : register(t0, space6);
StructuredBuffer<uint>        g_header    : register(t0, space7); // from 8: the map slot of each shadow view
RWStructuredBuffer<uint>      g_request   : register(u0, space10);

// The page under `uv`, and those the widest filter would reach into.
void request(uint slot, uint mip, float2 uv)
{
    VirtualMap map    = g_maps[slot];
    float      n      = vsm_pages(slot, mip);
    float2     at     = uv * n;
    float      margin = VSM_MARGIN_TEXELS / VSM_PAGE_TEXELS;
    int2       low    = max(int2(floor(at - margin)), int2(0, 0));
    int2       high   = min(int2(floor(at + margin)), int2(n - 1.0, n - 1.0));
    for (int y = low.y; y <= high.y; ++y)
    {
        for (int x = low.x; x <= high.x; ++x)
        {
            uint entry = vsm_entry(slot, mip, int2(x, y), map.window);
            if (g_request[entry] == 0u) { InterlockedOr(g_request[entry], 1u); }
        }
    }
}

void mark_sun(float3 world_pos, float footprint)
{
    float level = max(ceil(log2(footprint / g_maps[0].texel_size)), 0.0);
    for (uint slot = min(uint(level), g_mark.sun_levels - 1u); slot < g_mark.sun_levels; ++slot)
    {
        float4 clip = mul(g_maps[slot].view_projection, float4(world_pos, 1.0));
        float2 uv   = clip.xy * float2(0.5, -0.5) + 0.5;
        if (all(uv > 0.0) && all(uv < 1.0))
        {
            request(slot, 0u, uv);
            // Two levels coarser, for wide penumbrae.
            uint wide = min(slot + 2u, g_mark.sun_levels - 1u);
            clip      = mul(g_maps[wide].view_projection, float4(world_pos, 1.0));
            request(wide, 0u, clip.xy * float2(0.5, -0.5) + 0.5);
            return;
        }
    }
}

// +X, -X, +Y, -Y, +Z, -Z, as the lit shader picks them.
uint face_of(float3 d)
{
    float3 a = abs(d);
    if (a.x >= a.y && a.x >= a.z) { return d.x > 0.0 ? 0u : 1u; }
    if (a.y >= a.z) { return d.y > 0.0 ? 2u : 3u; }
    return d.z > 0.0 ? 4u : 5u;
}

void mark_local(LightData light, float3 world_pos, float footprint)
{
    if (light.shadow_index < 0 || distance(light.position, world_pos) > light.radius) { return; }
    uint view = uint(light.shadow_index);
    if (light.type != LIGHT_SPOT) { view += face_of(world_pos - light.position); }
    uint slot = g_header[8u + view];
    if (slot == 0xFFFFFFFF) { return; }

    VirtualMap map  = g_maps[slot];
    float4     clip = mul(map.view_projection, float4(world_pos, 1.0));
    if (clip.w < map.near_w) { return; }
    float2 uv = clip.xy / clip.w * float2(0.5, -0.5) + 0.5;
    if (any(uv < 0.0) || any(uv > 1.0)) { return; }
    uint mip = uint(clamp(floor(log2(footprint / (map.texel_size * clip.w))), 0.0, VSM_LOCAL_MIPS - 1.0));
    request(slot, mip, uv);
    request(slot, min(mip + 2u, VSM_LOCAL_MIPS - 1u), uv);
}

[numthreads(8, 8, 1)]
void CSMain(uint3 id : SV_DispatchThreadID)
{
    uint2 pixel = id.xy * 2u;
    if (any(pixel >= uint2(g_mark.depth_size))) { return; }
    float depth = g_depth.Load(int3(pixel, 0));
    if (depth <= 0.0) { return; } // the camera's depth is reversed
    float2 ndc   = (float2(pixel) + 0.5) / g_mark.depth_size * float2(2.0, -2.0) + float2(-1.0, 1.0);
    float4 world = mul(g_mark.inverse_view_projection, float4(ndc, depth, 1.0));
    float3 pos   = world.xyz / world.w + g_frame.camera_world_pos;

    float view_depth = dot(g_frame.cluster_depth_plane.xyz, pos) + g_frame.cluster_depth_plane.w;
    float footprint  = g_mark.pixel_size * view_depth;
    if (g_mark.sun_levels > 0u) { mark_sun(pos, footprint); }
    LightList list = punctual_lights(pos);
    for (uint i = 0; i < list.count; ++i)
    {
        mark_local(punctual_light(list, i), pos, footprint);
    }
}
