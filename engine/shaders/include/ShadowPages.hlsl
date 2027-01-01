#ifndef IG_VIRTUAL_SHADOW_COMMON
#define IG_VIRTUAL_SHADOW_COMMON

// Shadow maps drawn in pages into a pool. Sizes repeated in Lighting/ShadowPageLayout.h.
#define VSM_PAGE_TEXELS   128u
#define VSM_SUN_LEVELS    10u
#define VSM_SUN_BASE      10u // the slot of the sun's always requested map
#define VSM_LOCAL_FIRST   11u
#define VSM_LOCAL_MAPS    64u
#define VSM_SLOTS         (VSM_LOCAL_FIRST + VSM_LOCAL_MAPS)
#define VSM_SUN_PAGES     64u
#define VSM_BASE_PAGES    8u
#define VSM_LOCAL_PAGES   32u
#define VSM_LOCAL_MIPS    6u
#define VSM_BASE_OFFSET   (VSM_SUN_LEVELS * VSM_SUN_PAGES * VSM_SUN_PAGES)
#define VSM_LOCAL_OFFSET  (VSM_BASE_OFFSET + VSM_BASE_PAGES * VSM_BASE_PAGES)
#define VSM_LOCAL_ENTRIES 1365u // 32^2 + 16^2 + 8^2 + 4^2 + 2^2 + 1
#define VSM_ENTRIES       (VSM_LOCAL_OFFSET + VSM_LOCAL_MAPS * VSM_LOCAL_ENTRIES)
#define VSM_MASK_BASE     (VSM_SUN_LEVELS * 128u)
#define VSM_MASK_LOCAL    (VSM_MASK_BASE + 8u)
#define VSM_MASK_WORDS    (VSM_MASK_LOCAL + VSM_LOCAL_MAPS * 63u)
#define VSM_COUNT_WORDS   144u // sixteen counters and a bit per page of the largest pool
#define VSM_MARGIN_TEXELS 24.0 // the widest filter

struct VirtualMap
{
    float4x4 view_projection; // of the whole map
    int2     window;          // absolute page at the map's corner; zero for a local light
    uint     active;
    uint     generation;      // a change redraws every page
    float    texel_size;      // of mip 0, in world units; at distance one for a perspective map
    float    radius_scale;    // world radius to uv: orthographic, or at distance one
    float    near_w;          // perspective only
    uint     perspective;
};

struct PhysicalPage
{
    uint owner; // 0 free, else 1 + (slot | mip << 8)
    int  x;     // absolute page
    int  y;
    uint used;  // frame it was last asked for
    uint dirty;
    uint generation;
    uint drawn; // the frame it was last drawn
};

uint vsm_pages(uint slot, uint mip)
{
    if (slot < VSM_SUN_BASE) { return VSM_SUN_PAGES; }
    return slot == VSM_SUN_BASE ? VSM_BASE_PAGES : VSM_LOCAL_PAGES >> mip;
}

uint vsm_mips(uint slot)
{
    return slot < VSM_LOCAL_FIRST ? 1u : VSM_LOCAL_MIPS;
}

// Entries or mask rows before `mip` of a local map: n^2 or n summed over the finer ones.
uint vsm_entries_before(uint mip)
{
    return (1365u - ((1u << (2u * (6u - mip))) - 1u) / 3u);
}
uint vsm_rows_before(uint mip)
{
    return 63u - ((1u << (6u - mip)) - 1u);
}

// `local` counts from the window's corner. Sun levels wrap on the absolute page, so a page keeps its entry.
uint vsm_entry(uint slot, uint mip, int2 local, int2 window)
{
    uint n = vsm_pages(slot, mip);
    if (slot < VSM_SUN_BASE)
    {
        uint2 wrapped = uint2(local + window) & (VSM_SUN_PAGES - 1u);
        return slot * VSM_SUN_PAGES * VSM_SUN_PAGES + wrapped.y * n + wrapped.x;
    }
    if (slot == VSM_SUN_BASE) { return VSM_BASE_OFFSET + local.y * n + local.x; }
    return VSM_LOCAL_OFFSET + (slot - VSM_LOCAL_FIRST) * VSM_LOCAL_ENTRIES + vsm_entries_before(mip) +
           local.y * n + local.x;
}

// The word holding a page's dirty bit; a sun level's row is two words.
uint vsm_mask_word(uint slot, uint mip, int2 local)
{
    if (slot < VSM_SUN_BASE) { return slot * 128u + local.y * 2u + (uint(local.x) >> 5); }
    if (slot == VSM_SUN_BASE) { return VSM_MASK_BASE + local.y; }
    return VSM_MASK_LOCAL + (slot - VSM_LOCAL_FIRST) * 63u + vsm_rows_before(mip) + local.y;
}

// The pages of `mip` a sphere may cover, inclusive; false for none.
bool vsm_sphere_pages(VirtualMap map, uint slot, uint mip, float4 sphere, out int2 low, out int2 high)
{
    uint   n    = vsm_pages(slot, mip);
    float4 clip = mul(map.view_projection, float4(sphere.xyz, 1.0));
    float  r    = sphere.w * map.radius_scale;
    low         = int2(0, 0);
    high        = int2(n - 1u, n - 1u);
    if (map.perspective != 0u)
    {
        if (clip.w + sphere.w < map.near_w) { return false; }
        if (clip.w - sphere.w < map.near_w) { return true; } // around the light: every page
        r /= clip.w - sphere.w;
        clip.xy /= clip.w;
    }
    float2 uv = clip.xy * float2(0.5, -0.5) + 0.5;
    if (any(uv + r < 0.0) || any(uv - r > 1.0)) { return false; }
    low  = max(int2(floor((uv - r) * n)), low);
    high = min(int2(floor((uv + r) * n)), high);
    return true;
}

#endif
