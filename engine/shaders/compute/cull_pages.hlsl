// The paged mode of the cull: counts, places and writes a (instance, page) pair for each dirty page a caster covers,
// into one range per group. See add_paged_cull_pass.
#pragma pack_matrix(column_major)
#include "ShadowPages.hlsl"

struct PageCullConstants
{
    float4 planes[6];
    uint   instance_count;
    uint   slot;
    uint   group_count;
    uint   capacity;
};

struct CullInstance
{
    float4x4 world_matrix;
    uint     material_index;
    uint     first_index;
    int      base_vertex;
    uint     draw_group;
};

ConstantBuffer<PageCullConstants> g_cull      : register(b0, space4);
StructuredBuffer<float4>          g_bounds    : register(t0, space5);
RWStructuredBuffer<uint>          g_visible   : register(u0, space6);
RWStructuredBuffer<uint>          g_args      : register(u1, space7); // DrawIndexedArguments, five words each
StructuredBuffer<CullInstance>    g_instances : register(t0, space8);
StructuredBuffer<VirtualMap>      g_maps      : register(t0, space9);
StructuredBuffer<uint>            g_mask      : register(t0, space10);
StructuredBuffer<uint>            g_table     : register(t0, space11);
RWStructuredBuffer<uint>          g_visible_page : register(u2, space12); // parallel to g_visible
RWStructuredBuffer<uint>          g_group     : register(u3, space13);    // per group: counted, written
RWStructuredBuffer<uint>          g_counts    : register(u4, space14);    // [8]: pairs dropped; [16..]: pages that lost some

bool sphere_in_planes(float4 sphere)
{
    for (int i = 0; i < 6; ++i)
    {
        if (dot(g_cull.planes[i].xyz, sphere.xyz) + g_cull.planes[i].w < -sphere.w) { return false; }
    }
    return true;
}

// Calls for each dirty page under the sphere: counted when `write` is false.
void visit(uint instance, bool write)
{
    uint group = g_instances[instance].draw_group;
    if (group == 0xFFFFFFFF || !sphere_in_planes(g_bounds[instance])) { return; }

    VirtualMap map   = g_maps[g_cull.slot];
    uint       count = 0u;
    for (uint mip = 0; mip < vsm_mips(g_cull.slot); ++mip)
    {
        int2 low, high;
        if (!vsm_sphere_pages(map, g_cull.slot, mip, g_bounds[instance], low, high)) { continue; }
        for (int y = low.y; y <= high.y; ++y)
        {
            for (int word = low.x >> 5; word <= high.x >> 5; ++word)
            {
                uint from = uint(max(low.x - word * 32, 0));
                uint to   = uint(min(high.x - word * 32, 31));
                uint bits = g_mask[vsm_mask_word(g_cull.slot, mip, int2(word * 32, y))] &
                            (0xFFFFFFFFu << from) & (0xFFFFFFFFu >> (31u - to));
                if (!write)
                {
                    count += countbits(bits);
                    continue;
                }
                while (bits != 0u)
                {
                    int2 local = int2(word * 32 + int(firstbitlow(bits)), y);
                    bits &= bits - 1u;
                    uint at;
                    InterlockedAdd(g_group[group * 2 + 1], 1u, at);
                    uint physical = g_table[vsm_entry(g_cull.slot, mip, local, map.window)] - 1u;
                    if (at >= g_args[group * 5 + 1])
                    {
                        InterlockedOr(g_counts[16u + (physical >> 5)], 1u << (physical & 31u));
                        continue;
                    }
                    uint place            = g_args[group * 5 + 4] + at;
                    g_visible[place]      = instance;
                    g_visible_page[place] = physical;
                }
            }
        }
    }
    if (count > 0u)
    {
        InterlockedAdd(g_group[group * 2], count);
    }
}

[numthreads(64, 1, 1)]
void ResetMain(uint3 id : SV_DispatchThreadID)
{
    if (id.x < g_cull.group_count * 2) { g_group[id.x] = 0u; }
}

[numthreads(64, 1, 1)]
void CountMain(uint3 id : SV_DispatchThreadID)
{
    if (id.x < g_cull.instance_count) { visit(id.x, false); }
}

[numthreads(1, 1, 1)]
void PlaceMain()
{
    uint base = 0u;
    for (uint g = 0; g < g_cull.group_count; ++g)
    {
        uint count = min(g_group[g * 2], g_cull.capacity - base);
        g_counts[8] += g_group[g * 2] - count;
        g_args[g * 5 + 1]    = count;
        g_args[g * 5 + 4]    = base;
        base += count;
    }
}

[numthreads(64, 1, 1)]
void FillMain(uint3 id : SV_DispatchThreadID)
{
    if (id.x < g_cull.instance_count) { visit(id.x, true); }
}
