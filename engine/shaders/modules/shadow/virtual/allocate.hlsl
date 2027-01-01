// Gives every requested entry a physical page, and writes the dirty bits of what has to be drawn.
#pragma pack_matrix(column_major)
#include "ShadowPages.hlsl"

struct AllocateConstants
{
    uint page_count;
    uint frame;
    uint coarse_only; // the first of the two rounds
    uint budget; // pages drawn a frame, beside the always requested and the overdue
};

// Counters: empty, old and recent candidates, taken, overflowed, requested, drawn, cached.
#define COUNT_EMPTY     0u
#define COUNT_OLD       1u
#define COUNT_RECENT    2u
#define COUNT_TAKEN     3u
#define COUNT_OVERFLOW  4u
#define COUNT_REQUESTED 5u
#define COUNT_DRAWN     6u
#define COUNT_CACHED    7u
#define COUNT_DROPPED   8u  // pairs that did not fit, by cull_pages.hlsl
#define COUNT_SPENT     9u
#define COUNT_LOST      16u // from here, a bit per physical page that lost pairs
// Frames an out of date page waits at most.
#define VSM_MAX_WAIT    8u

ConstantBuffer<AllocateConstants> g_allocate : register(b0, space4);
StructuredBuffer<VirtualMap>      g_maps     : register(t0, space5);
RWStructuredBuffer<PhysicalPage>  g_pages    : register(u0, space7);
RWStructuredBuffer<uint>          g_table    : register(u1, space8);
RWStructuredBuffer<uint>          g_request  : register(u2, space9);
RWStructuredBuffer<uint>          g_free     : register(u3, space10); // three lists of page_count each
RWStructuredBuffer<uint>          g_counts   : register(u4, space11);
RWStructuredBuffer<uint>          g_mask     : register(u5, space12);
RWStructuredBuffer<uint>          g_dirty    : register(u6, space13); // physical pages to clear

// The sun's base map and the coarse mips, which everything else falls back to.
bool always_drawn(uint slot, uint mip)
{
    return slot == VSM_SUN_BASE || (slot >= VSM_LOCAL_FIRST && mip >= 3u);
}

bool within_budget()
{
    uint spent;
    InterlockedAdd(g_counts[COUNT_SPENT], 1u, spent);
    return spent < g_allocate.budget;
}

void draw_page(uint physical, uint slot, uint mip, int2 local)
{
    uint at;
    InterlockedAdd(g_counts[COUNT_DRAWN], 1u, at);
    g_dirty[at] = physical;
    g_pages[physical].drawn = g_allocate.frame;
    InterlockedOr(g_mask[vsm_mask_word(slot, mip, local)], 1u << (uint(local.x) & 31u));
}

[numthreads(64, 1, 1)]
void CandidatesMain(uint3 id : SV_DispatchThreadID)
{
    uint physical = id.x;
    if (physical >= g_allocate.page_count) { return; }
    PhysicalPage page = g_pages[physical];
    uint         list = COUNT_EMPTY;
    if (page.owner != 0u)
    {
        uint       slot  = (page.owner - 1u) & 0xFFu;
        uint       mip   = (page.owner - 1u) >> 8;
        VirtualMap map   = g_maps[slot];
        int2       local = int2(page.x, page.y) - (map.window >> int(mip));
        if (g_request[vsm_entry(slot, mip, local, map.window)] != 0u)
        {
            g_pages[physical].used = g_allocate.frame;
            if (page.dirty != 0u)
            {
                // Waiting pages keep what they held.
                bool overdue = g_allocate.frame - page.dirty >= VSM_MAX_WAIT;
                if (always_drawn(slot, mip) || within_budget() || overdue)
                {
                    draw_page(physical, slot, mip, local);
                }
            }
            else
            {
                InterlockedAdd(g_counts[COUNT_CACHED], 1u);
            }
            return;
        }
        list = g_allocate.frame - page.used > 60u ? COUNT_OLD : COUNT_RECENT;
    }
    uint at;
    InterlockedAdd(g_counts[list], 1u, at);
    g_free[list * g_allocate.page_count + at] = physical;
}

// The free page of a place in the queue: empty ones first, then the longest unused.
bool take_page(uint at, out uint physical)
{
    physical = 0u;
    for (uint list = COUNT_EMPTY; list <= COUNT_RECENT; ++list)
    {
        uint count = g_counts[list];
        if (at < count)
        {
            physical = g_free[list * g_allocate.page_count + at];
            return true;
        }
        at -= count;
    }
    return false;
}

// The map, mip and page an entry stands for.
void decode_entry(uint entry, out uint slot, out uint mip, out int2 local)
{
    mip = 0u;
    if (entry < VSM_BASE_OFFSET)
    {
        slot         = entry / (VSM_SUN_PAGES * VSM_SUN_PAGES);
        uint2 wrapped = uint2(entry % VSM_SUN_PAGES, (entry / VSM_SUN_PAGES) % VSM_SUN_PAGES);
        local        = int2((wrapped - uint2(g_maps[slot].window)) & (VSM_SUN_PAGES - 1u));
        return;
    }
    if (entry < VSM_LOCAL_OFFSET)
    {
        slot  = VSM_SUN_BASE;
        local = int2((entry - VSM_BASE_OFFSET) % VSM_BASE_PAGES, (entry - VSM_BASE_OFFSET) / VSM_BASE_PAGES);
        return;
    }
    uint at = entry - VSM_LOCAL_OFFSET;
    slot    = VSM_LOCAL_FIRST + at / VSM_LOCAL_ENTRIES;
    at %= VSM_LOCAL_ENTRIES;
    while (mip + 1u < VSM_LOCAL_MIPS && at >= vsm_entries_before(mip + 1u)) { ++mip; }
    at -= vsm_entries_before(mip);
    local = int2(at % (VSM_LOCAL_PAGES >> mip), at / (VSM_LOCAL_PAGES >> mip));
}

[numthreads(64, 1, 1)]
void AllocateMain(uint3 id : SV_DispatchThreadID)
{
    uint entry = id.x;
    if (entry >= VSM_ENTRIES || g_request[entry] == 0u) { return; }
    uint slot, mip;
    int2 local;
    decode_entry(entry, slot, mip, local);
    bool coarse = always_drawn(slot, mip);
    if (coarse != (g_allocate.coarse_only != 0u)) { return; }
    InterlockedAdd(g_counts[COUNT_REQUESTED], 1u);
    if (g_table[entry] != 0u) { return; }
    // Left out of the table, so that a coarser page serves until its turn.
    if (!coarse && !within_budget()) { return; }

    uint at, physical;
    InterlockedAdd(g_counts[COUNT_TAKEN], 1u, at);
    if (!take_page(at, physical))
    {
        InterlockedAdd(g_counts[COUNT_OVERFLOW], 1u);
        return;
    }
    VirtualMap   map  = g_maps[slot];
    PhysicalPage page = g_pages[physical];
    if (page.owner != 0u)
    {
        uint old_slot = (page.owner - 1u) & 0xFFu;
        uint old_mip  = (page.owner - 1u) >> 8;
        int2 window   = g_maps[old_slot].window;
        g_table[vsm_entry(old_slot, old_mip, int2(page.x, page.y) - (window >> int(old_mip)), window)] = 0u;
    }
    int2 absolute   = local + (map.window >> int(mip));
    page.owner      = 1u + (slot | (mip << 8));
    page.x          = absolute.x;
    page.y          = absolute.y;
    page.used       = g_allocate.frame;
    page.dirty      = g_allocate.frame;
    page.generation = map.generation;
    g_pages[physical] = page;
    g_table[entry]    = physical + 1u;
    draw_page(physical, slot, mip, local);
}

// Once the drawing is recorded, what was drawn is clean.
[numthreads(64, 1, 1)]
void CleanMain(uint3 id : SV_DispatchThreadID)
{
    if (id.x >= g_counts[COUNT_DRAWN]) { return; }
    uint physical = g_dirty[id.x];
    if ((g_counts[COUNT_LOST + (physical >> 5)] & (1u << (physical & 31u))) == 0u)
    {
        g_pages[physical].dirty = 0u;
    }
}
