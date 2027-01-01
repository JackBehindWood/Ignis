// Rebuilds the page table from the physical pages, dirtying those a changed caster covers.
#pragma pack_matrix(column_major)
#include "ShadowPages.hlsl"

struct UpdateConstants
{
    uint page_count;
    uint sphere_count;
    uint frame;
    uint all_dirty;
};

ConstantBuffer<UpdateConstants> g_update  : register(b0, space4);
StructuredBuffer<VirtualMap>    g_maps    : register(t0, space5);
StructuredBuffer<float4>        g_spheres : register(t0, space6);
RWStructuredBuffer<PhysicalPage> g_pages  : register(u0, space7);
RWStructuredBuffer<uint>        g_table   : register(u1, space8);
RWStructuredBuffer<uint>        g_request : register(u2, space9);
RWStructuredBuffer<uint>        g_counts  : register(u4, space11);
RWStructuredBuffer<uint>        g_mask    : register(u5, space12);

[numthreads(64, 1, 1)]
void ClearMain(uint3 id : SV_DispatchThreadID)
{
    if (id.x >= VSM_ENTRIES) { return; }
    if (id.x < VSM_COUNT_WORDS) { g_counts[id.x] = 0u; }
    if (id.x < VSM_MASK_WORDS) { g_mask[id.x] = 0u; }
    g_table[id.x] = 0u;
    // What is always asked for: the sun's base map and each local map's one page mip.
    bool base = id.x >= VSM_BASE_OFFSET && id.x < VSM_LOCAL_OFFSET && g_maps[VSM_SUN_BASE].active != 0u;
    bool last = false;
    if (id.x >= VSM_LOCAL_OFFSET)
    {
        uint local = id.x - VSM_LOCAL_OFFSET;
        last       = local % VSM_LOCAL_ENTRIES == VSM_LOCAL_ENTRIES - 1u &&
               g_maps[VSM_LOCAL_FIRST + local / VSM_LOCAL_ENTRIES].active != 0u;
    }
    g_request[id.x] = base || last ? 1u : 0u;
}

[numthreads(64, 1, 1)]
void PagesMain(uint3 id : SV_DispatchThreadID)
{
    if (id.x >= g_update.page_count) { return; }
    PhysicalPage page = g_pages[id.x];
    if (page.owner == 0u) { return; }

    uint       slot  = (page.owner - 1u) & 0xFFu;
    uint       mip   = (page.owner - 1u) >> 8;
    VirtualMap map   = g_maps[slot];
    int2       local = int2(page.x, page.y) - (map.window >> int(mip));
    int        n     = int(vsm_pages(slot, mip));
    if (map.active == 0u || any(local < 0) || any(local >= n))
    {
        g_pages[id.x].owner = 0u;
        return;
    }
    if (page.generation != map.generation || g_update.all_dirty != 0u)
    {
        page.dirty      = page.dirty != 0u ? page.dirty : g_update.frame;
        page.generation = map.generation;
    }
    for (uint i = 0; i < g_update.sphere_count && page.dirty == 0u; ++i)
    {
        int2 low, high;
        if (g_spheres[i].w >= 0.0 && vsm_sphere_pages(map, slot, mip, g_spheres[i], low, high) &&
            all(local >= low) && all(local <= high))
        {
            page.dirty = g_update.frame;
        }
    }
    g_pages[id.x]                                  = page;
    g_table[vsm_entry(slot, mip, local, map.window)] = id.x + 1u;
}
