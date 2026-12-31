#pragma pack_matrix(column_major)

struct CullConstants
{
    float4 planes[6];
    uint   instance_count;
    uint   first_argument; // of the view's groups
    uint2  _pad;
};

struct CullInstance // GPUInstanceData
{
    float4x4 world_matrix;
    uint     material_index;
    uint     first_index;
    int      base_vertex;
    uint     draw_group; // ~0 for what is not culled here
};

// Each binding in its own space — msl_buffer = desc_set (one resource per space, no collision).
ConstantBuffer<CullConstants>  g_cull      : register(b0, space4);
StructuredBuffer<float4>       g_bounds    : register(t0, space5); // centre, radius
RWStructuredBuffer<uint>       g_visible   : register(u0, space6);
RWStructuredBuffer<uint>       g_args      : register(u1, space7); // DrawIndexedArguments, five words each
StructuredBuffer<CullInstance> g_instances : register(t0, space8);

bool sphere_in_frustum(float4 sphere)
{
    for (int i = 0; i < 6; ++i)
    {
        if (dot(g_cull.planes[i].xyz, sphere.xyz) + g_cull.planes[i].w < -sphere.w)
        {
            return false;
        }
    }
    return true;
}

[numthreads(64, 1, 1)]
void CSMain(uint3 id : SV_DispatchThreadID)
{
    const uint instance = id.x;
    if (instance >= g_cull.instance_count) { return; }

    const uint group = g_instances[instance].draw_group;
    if (group == 0xFFFFFFFF || !sphere_in_frustum(g_bounds[instance])) { return; }

    const uint argument = (g_cull.first_argument + group) * 5;
    uint       slot;
    InterlockedAdd(g_args[argument + 1], 1u, slot);
    g_visible[g_args[argument + 4] + slot] = instance;
}
