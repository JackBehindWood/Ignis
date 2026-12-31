// Colours each pixel by the page its shadow comes from: green kept from an earlier frame, orange drawn this frame,
// red needed and missing. The sun's level where there is one, else the first local light reaching the pixel.
#pragma pack_matrix(column_major)
#include "Bindings.hlsl"
#include "Lights.hlsl"
#include "ShadowPages.hlsl"

struct DebugConstants
{
    float4x4 inverse_view_projection;
    uint2    size;
    float    pixel_size; // world size of a pixel at depth one
    uint     sun_levels;
    uint     frame;
    uint3    _pad;
};

ConstantBuffer<DebugConstants> g_debug : register(b0, space4);
Texture2D<float>               g_depth : register(t0, space5);
StructuredBuffer<VirtualMap>   g_maps  : register(t0, space6);
StructuredBuffer<uint>         g_header : register(t0, space7);
StructuredBuffer<uint>         g_table : register(t0, space10);
StructuredBuffer<PhysicalPage> g_pages : register(t0, space11);
Texture2D<float4>              g_color : register(t1, space12);
RWTexture2D<float4>            g_out   : register(u2, space13);

// The colour of the page under `uv`, darker on its edges.
float3 page_colour(uint slot, uint mip, float2 uv)
{
    float2 at    = uv * vsm_pages(slot, mip);
    uint   entry = g_table[vsm_entry(slot, mip, int2(at), g_maps[slot].window)];
    float3 colour = float3(1.0, 0.05, 0.05);
    if (entry != 0u)
    {
        colour = g_pages[entry - 1u].drawn == g_debug.frame ? float3(1.0, 0.45, 0.0) : float3(0.1, 0.8, 0.2);
    }
    float2 within = frac(at);
    float  edge   = min(min(within.x, within.y), min(1.0 - within.x, 1.0 - within.y));
    return edge < 0.02 ? colour * 0.25 : colour;
}

bool sun_colour(float3 pos, float footprint, out float3 colour)
{
    colour      = float3(0.0, 0.0, 0.0);
    float level = max(ceil(log2(footprint / g_maps[0].texel_size)), 0.0);
    for (uint slot = min(uint(level), g_debug.sun_levels - 1u); slot < g_debug.sun_levels; ++slot)
    {
        float4 clip = mul(g_maps[slot].view_projection, float4(pos, 1.0));
        float2 uv   = clip.xy * float2(0.5, -0.5) + 0.5;
        if (all(uv > 0.0) && all(uv < 1.0))
        {
            // Every other level is paler, to tell them apart.
            colour = lerp(page_colour(slot, 0u, uv), float3(1.0, 1.0, 1.0), (slot & 1u) != 0u ? 0.25 : 0.0);
            return true;
        }
    }
    return false;
}

bool local_colour(LightData light, float3 pos, float footprint, out float3 colour)
{
    colour = float3(0.0, 0.0, 0.0);
    if (light.shadow_index < 0 || distance(light.position, pos) > light.radius) { return false; }
    uint view = uint(light.shadow_index);
    if (light.type != LIGHT_SPOT)
    {
        float3 d = pos - light.position;
        float3 a = abs(d);
        view += a.x >= a.y && a.x >= a.z ? (d.x > 0.0 ? 0u : 1u)
                : a.y >= a.z             ? (d.y > 0.0 ? 2u : 3u)
                                         : (d.z > 0.0 ? 4u : 5u);
    }
    uint slot = g_header[8u + view];
    if (slot == 0xFFFFFFFF) { return false; }
    VirtualMap map  = g_maps[slot];
    float4     clip = mul(map.view_projection, float4(pos, 1.0));
    if (clip.w < map.near_w) { return false; }
    float2 uv = clip.xy / clip.w * float2(0.5, -0.5) + 0.5;
    if (any(uv <= 0.0) || any(uv >= 1.0)) { return false; }
    uint mip = uint(clamp(floor(log2(footprint / (map.texel_size * clip.w))), 0.0, VSM_LOCAL_MIPS - 1.0));
    colour   = page_colour(slot, mip, uv);
    return true;
}

[numthreads(8, 8, 1)]
void CSMain(uint3 id : SV_DispatchThreadID)
{
    if (any(id.xy >= g_debug.size)) { return; }
    float3 scene = g_color.Load(int3(id.xy, 0)).rgb;
    float  grey  = dot(scene, float3(0.2126, 0.7152, 0.0722));
    float  depth = g_depth.Load(int3(id.xy, 0));
    float3 colour = float3(0.0, 0.0, 0.0);
    bool   found  = false;
    if (depth > 0.0) // the camera's depth is reversed
    {
        float2 ndc   = (float2(id.xy) + 0.5) / g_debug.size * float2(2.0, -2.0) + float2(-1.0, 1.0);
        float4 world = mul(g_debug.inverse_view_projection, float4(ndc, depth, 1.0));
        float3 pos   = world.xyz / world.w + g_frame.camera_world_pos;

        float view_depth = dot(g_frame.cluster_depth_plane.xyz, pos) + g_frame.cluster_depth_plane.w;
        float footprint  = g_debug.pixel_size * view_depth;
        if (g_debug.sun_levels > 0u) { found = sun_colour(pos, footprint, colour); }
        LightList list = punctual_lights(pos);
        for (uint i = 0; i < list.count && !found; ++i)
        {
            found = local_colour(punctual_light(list, i), pos, footprint, colour);
        }
    }
    g_out[id.xy] = float4(found ? colour * (0.25 + saturate(grey)) : scene, 1.0);
}
