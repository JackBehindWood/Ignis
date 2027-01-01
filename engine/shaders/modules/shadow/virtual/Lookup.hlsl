// The virtual side of the shadow slot: the page table lookup and PCSS over pages. Included by modules/shadow/Shadow.hlsl,
// whose disc_tap it uses.
#include "ShadowPages.hlsl"

Texture2D<float> g_vsm_pool : register(IG_SHADOW_T0, space2);
// The header: enabled, sun levels, pool pages across and down, a pixel's size at depth one; from 8, the map slot
// of each shadow view.
StructuredBuffer<uint>         g_vsm_header : register(t0, IG_SHADOW_SPACE0);
StructuredBuffer<VirtualMap>   g_vsm_maps   : register(t0, IG_SHADOW_SPACE1);
StructuredBuffer<uint>         g_vsm_table  : register(t0, IG_SHADOW_SPACE2);
StructuredBuffer<PhysicalPage> g_vsm_pages  : register(t0, IG_SHADOW_SPACE3);

bool vsm_enabled()
{
    return g_vsm_header[0] != 0u;
}

// A place in a map at one mip: uv of the map and the depth stored there.
struct VsmPlace
{
    uint  slot;
    uint  mip;
    float2 uv;
    float  depth;
};

// The physical page holding a page of the map, or false.
bool vsm_find(uint slot, uint mip, int2 page, out uint physical)
{
    physical = 0u;
    int n    = int(vsm_pages(slot, mip));
    if (any(page < 0) || any(page >= n)) { return false; }
    uint entry = g_vsm_table[vsm_entry(slot, mip, page, g_vsm_maps[slot].window)];
    if (entry == 0u) { return false; }
    physical = entry - 1u;
    return true;
}

// Where a physical page starts in the pool, in texels.
float2 vsm_page_origin(uint physical, uint across)
{
    return float2(physical % across, physical / across) * VSM_PAGE_TEXELS;
}

// Texel in the pool of a map texel, kept inside `home` where the page it falls in is missing. Most taps stay in the
// home page and look nothing up.
float2 vsm_pool_texel(VsmPlace at, float2 texel, int2 home, float2 home_origin, uint across)
{
    float2 within = texel - float2(home) * VSM_PAGE_TEXELS;
    if (any(within < 0.5) || any(within > VSM_PAGE_TEXELS - 0.5))
    {
        int2 page = int2(floor(texel / VSM_PAGE_TEXELS));
        uint physical;
        if (any(page != home) && vsm_find(at.slot, at.mip, page, physical))
        {
            float2 inside = clamp(texel - float2(page) * VSM_PAGE_TEXELS, 0.5, VSM_PAGE_TEXELS - 0.5);
            return vsm_page_origin(physical, across) + inside;
        }
    }
    return home_origin + clamp(within, 0.5, VSM_PAGE_TEXELS - 0.5);
}

bool vsm_project(uint slot, float3 world_pos, out float2 uv, out float depth, out float w)
{
    VirtualMap map  = g_vsm_maps[slot];
    float4     clip = mul(map.view_projection, float4(world_pos, 1.0));
    w               = clip.w;
    uv              = clip.xy / max(clip.w, 1e-5) * float2(0.5, -0.5) + 0.5;
    depth           = clip.z / max(clip.w, 1e-5);
    return map.active != 0u && clip.w > 0.0 && all(uv >= 0.0) && all(uv <= 1.0) && depth <= 1.0;
}

// The receiver plane's depth change per unit of map uv.
float2 vsm_gradient(uint slot, float3 world_pos, float3 N, float2 uv, float depth)
{
    float3 T = normalize(cross(N, abs(N.y) < 0.99 ? float3(0, 1, 0) : float3(1, 0, 0)));
    float3 B = cross(N, T);
    float2 uv_t, uv_b;
    float  depth_t, depth_b, w;
    vsm_project(slot, world_pos + T * 0.01, uv_t, depth_t, w);
    vsm_project(slot, world_pos + B * 0.01, uv_b, depth_b, w);
    float3 da  = float3(uv_t - uv, depth_t - depth);
    float3 db  = float3(uv_b - uv, depth_b - depth);
    float  det = da.x * db.y - da.y * db.x;
    if (abs(det) < 1e-14) { return float2(0.0, 0.0); }
    return float2(da.z * db.y - da.y * db.z, da.x * db.z - da.z * db.x) / det;
}

// The plane's depth at a tap `offset` texels from the centre; a receiver seen edge on keeps a bounded slope.
float vsm_plane(float2 gradient, float2 offset, float steepest)
{
    float most = steepest * length(offset);
    return clamp(dot(gradient, offset), -most, most);
}

// PCSS in one map, starting at `mip` and falling to coarser ones; false when no page holds the place.
// `source`: the light's radius, or for the sun the tangent of its angular radius.
bool vsm_filter(uint slot, uint mip, float3 world_pos, float3 N, float source, uint2 pixel, out float lit)
{
    lit = 1.0;
    VsmPlace at;
    float    w;
    at.slot = slot;
    if (!vsm_project(slot, world_pos, at.uv, at.depth, w)) { return false; }
    VirtualMap map = g_vsm_maps[slot];
    uint       physical;
    int2       home;
    float      across;
    for (at.mip = mip;; ++at.mip)
    {
        if (at.mip >= vsm_mips(slot)) { return false; }
        across = vsm_pages(slot, at.mip);
        home   = int2(at.uv * across);
        if (vsm_find(slot, at.mip, home, physical)) { break; }
    }
    bool  perspective = map.perspective != 0u;
    float texels      = across * VSM_PAGE_TEXELS;
    float texel       = map.texel_size * float(1u << at.mip) * (perspective ? w : 1.0);
    float2 centre     = at.uv * texels;
    // Depth per world unit along the map's axis, and what the receiver's plane leaves to bias: a texel.
    float per_world = perspective ? map.near_w / (w * w) : length(map.view_projection[2].xyz);
    float bias      = texel * per_world;
    float steepest  = 16.0 * texel * per_world;
    float2 gradient = vsm_gradient(slot, world_pos, N, at.uv, at.depth) / texels;
    float phi       = noise_of(pixel, g_frame.shadow_frame).x * 6.28318530718;

    // The atlas's counts: accumulation averages the turning noise, so High takes fewer taps under it.
    bool  ultra        = g_frame.shadow_quality > 1u;
    bool  accumulating = g_frame.shadow_frame != 0u;
    uint  searches     = ultra ? 16u : accumulating ? 6u : 8u;
    uint  taps         = ultra ? 32u : accumulating ? 8u : 12u;
    uint2  pool_pages = uint2(g_vsm_header[2], g_vsm_header[3]);
    float2 origin     = vsm_page_origin(physical, pool_pages.x);
    float search   = clamp((perspective ? source : 30.0 * source) / texel, 1.5, VSM_MARGIN_TEXELS);
    float blocked  = 0.0;
    float found    = 0.0;
    for (uint i = 0; i < searches && g_frame.shadow_quality != 0u; ++i)
    {
        float2 offset = disc_tap(i, searches, phi) * search;
        float2 pool   = vsm_pool_texel(at, centre + offset, home, origin, pool_pages.x);
        float  depth = g_vsm_pool.Load(int3(pool, 0));
        if (depth < at.depth + vsm_plane(gradient, offset, steepest) - bias)
        {
            blocked += perspective ? map.near_w / max(1.0 - depth, 1e-6) : depth;
            found += 1.0;
        }
    }
    float radius = 1.0;
    if (g_frame.shadow_quality != 0u)
    {
        if (found == 0.0) { return true; }
        blocked /= found;
        float width = perspective ? source * max(w - blocked, 0.0) / blocked
                                  : source * max(at.depth - blocked, 0.0) / per_world;
        radius      = width / texel;
        // Too wide for this level's filter: the same place two levels coarser, which marking asked for too.
        uint coarser = perspective ? at.mip + 2u : at.mip;
        uint wide    = perspective ? slot : min(slot + 2u, g_vsm_header[1] - 1u);
        bool can     = perspective ? coarser < vsm_mips(slot) : slot < VSM_SUN_BASE && wide > slot;
        if (radius > VSM_MARGIN_TEXELS && can)
        {
            VsmPlace far = at;
            float    far_w;
            far.slot = wide;
            far.mip  = coarser;
            uint far_physical;
            if (vsm_project(wide, world_pos, far.uv, far.depth, far_w))
            {
                float far_texels = vsm_pages(wide, coarser) * VSM_PAGE_TEXELS;
                int2  far_home   = int2(far.uv * far_texels / VSM_PAGE_TEXELS);
                if (vsm_find(wide, coarser, far_home, far_physical))
                {
                    at       = far;
                    home     = far_home;
                    physical = far_physical;
                    centre   = far.uv * far_texels;
                    origin = vsm_page_origin(far_physical, pool_pages.x);
                    radius *= 0.25;
                    float far_texel = g_vsm_maps[wide].texel_size * float(1u << coarser) * (perspective ? far_w : 1.0);
                    float far_world = perspective ? g_vsm_maps[wide].near_w / (far_w * far_w)
                                                  : length(g_vsm_maps[wide].view_projection[2].xyz);
                    bias     = far_texel * far_world;
                    steepest = 16.0 * bias;
                    gradient = vsm_gradient(wide, world_pos, N, far.uv, far.depth) / far_texels;
                }
            }
        }
        radius = clamp(radius, 1.0, VSM_MARGIN_TEXELS);
    }
    float2 pool_size = float2(pool_pages) * VSM_PAGE_TEXELS;
    lit              = 0.0;
    for (uint i = 0; i < taps; ++i)
    {
        float2 offset = disc_tap(i, taps, phi) * radius;
        float2 pool   = vsm_pool_texel(at, centre + offset, home, origin, pool_pages.x);
        lit += g_vsm_pool.SampleCmpLevelZero(g_shadow_sampler, pool / pool_size,
                                             at.depth + vsm_plane(gradient, offset, steepest) - bias);
    }
    lit /= float(taps);
    return true;
}

float vsm_sun(float3 world_pos, float3 N, float source, float footprint, uint2 pixel)
{
    uint  levels = g_vsm_header[1];
    float level  = max(ceil(log2(footprint / g_vsm_maps[0].texel_size)), 0.0);
    for (uint slot = min(uint(level), levels - 1u); slot < levels; ++slot)
    {
        float  lit;
        float3 at = world_pos + N * g_vsm_maps[slot].texel_size * 2.0;
        if (vsm_filter(slot, 0u, at, N, source, pixel, lit)) { return lit; }
    }
    float lit;
    vsm_filter(VSM_SUN_BASE, 0u, world_pos + N * g_vsm_maps[VSM_SUN_BASE].texel_size * 2.0, N, source, pixel, lit);
    return lit;
}

float vsm_local(uint view, float3 world_pos, float3 N, float source, float footprint, uint2 pixel)
{
    uint slot = g_vsm_header[8u + view];
    if (slot == 0xFFFFFFFF) { return 1.0; }
    VirtualMap map = g_vsm_maps[slot];
    float      w   = mul(map.view_projection, float4(world_pos, 1.0)).w;
    uint       mip = uint(clamp(ceil(log2(footprint / (map.texel_size * w))), 0.0, VSM_LOCAL_MIPS - 1.0));
    float      lit;
    vsm_filter(slot, mip, world_pos + N * map.texel_size * w * 2.0, N, source, pixel, lit);
    return lit;
}

// A pixel's size in the world at a surface.
float vsm_footprint(float3 world_pos)
{
    float depth = dot(g_frame.cluster_depth_plane.xyz, world_pos) + g_frame.cluster_depth_plane.w;
    return asfloat(g_vsm_header[4]) * max(depth, 1e-3);
}

// One tap in a map's coarsest pages, for a point in the air.
float vsm_tap(uint slot, float3 world_pos)
{
    VsmPlace at;
    float    w;
    at.slot = slot;
    at.mip  = vsm_mips(slot) - 1u;
    if (!vsm_project(slot, world_pos, at.uv, at.depth, w)) { return 1.0; }
    float texels = vsm_pages(slot, at.mip) * VSM_PAGE_TEXELS;
    int2  home   = int2(at.uv * texels / VSM_PAGE_TEXELS);
    uint  physical;
    if (!vsm_find(slot, at.mip, home, physical)) { return 1.0; }
    float2 pool = vsm_pool_texel(at, at.uv * texels, home, vsm_page_origin(physical, g_vsm_header[2]), g_vsm_header[2]);
    return g_vsm_pool.SampleCmpLevelZero(g_shadow_sampler, pool / (float2(g_vsm_header[2], g_vsm_header[3]) * VSM_PAGE_TEXELS),
                                         at.depth);
}
