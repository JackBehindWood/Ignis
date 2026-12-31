// Puts what a material's vertex shader returns under an identity view_projection, a world position, into its page's
// place in the pool, cut at the page's edges. ShaderCache::get_paged_shadow_variant writes the entry point.
#include "ShadowPages.hlsl"

struct PageConstants
{
    uint2 pool_pages;
};

StructuredBuffer<VirtualMap>   g_page_maps    : register(t0, space10);
StructuredBuffer<PhysicalPage> g_page_list    : register(t0, space11);
StructuredBuffer<uint>         g_visible_page : register(t0, space12); // parallel to g_visible_indices
ConstantBuffer<PageConstants>  g_page_pool    : register(b0, space24);

struct PagedPosition
{
    float4 position;
    float4 clip;
};

struct PagedOut
{
    VertexOut material;
    float4    clip : SV_ClipDistance;
};

PagedPosition ig_place(float4 world, uint instance_id)
{
    uint         physical = g_visible_page[instance_id];
    PhysicalPage page     = g_page_list[physical];
    uint         slot     = (page.owner - 1u) & 0xFFu;
    uint         mip      = (page.owner - 1u) >> 8;
    VirtualMap   map      = g_page_maps[slot];
    float        n        = vsm_pages(slot, mip);
    int2         local    = int2(page.x, page.y) - (map.window >> int(mip));
    float4       clip     = mul(map.view_projection, world);
    float        w        = clip.w;
    // The page's own uv, still multiplied by w.
    float2 at = float2(0.5 * w + 0.5 * clip.x, 0.5 * w - 0.5 * clip.y) * n - float2(local) * w;

    PagedPosition o;
    o.clip       = float4(at.x, w - at.x, at.y, w - at.y);
    float2 place = float2(physical % g_page_pool.pool_pages.x, physical / g_page_pool.pool_pages.x);
    float2 pool  = (place * w + at) / float2(g_page_pool.pool_pages);
    // Casters between the sun and the map's near plane are flattened onto it.
    float z    = map.perspective != 0u ? clip.z : max(clip.z, 0.0);
    o.position = float4(2.0 * pool.x - w, w - 2.0 * pool.y, z, w);
    return o;
}
