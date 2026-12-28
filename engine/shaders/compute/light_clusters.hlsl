// Writes each cluster's list of the local lights that reach it, in the order of g_lights.
#include "Bindings.hlsl"
#include "Lights.hlsl"

struct ClusterConstants
{
    float4x4 view;
    float4   projection; // x and y scale, then x and y offset
    float4   params;
    uint     first_light;
    uint     light_count;
    uint2    _pad;
};
ConstantBuffer<ClusterConstants> g_clusters       : register(b0, space4);
RWStructuredBuffer<uint>         g_cluster_output : register(u0, space10);

// Wronski's test of a cone against a sphere.
bool cone_misses(float3 apex, float3 axis, float range, float cos_angle, float3 centre, float radius)
{
    float3 v      = centre - apex;
    float  along  = dot(v, axis);
    float  across = sqrt(max(dot(v, v) - along * along, 0.0));
    float  sine   = sqrt(saturate(1.0 - cos_angle * cos_angle));
    return cos_angle * across - along * sine > radius || along > radius + range || along < -radius;
}

[numthreads(64, 1, 1)]
void CSMain(uint3 id : SV_DispatchThreadID)
{
    const uint cluster = id.x;
    if (cluster >= CLUSTER_COLUMNS * CLUSTER_ROWS * CLUSTER_SLICES) { return; }

    const uint3 cell = uint3(cluster % CLUSTER_COLUMNS, (cluster / CLUSTER_COLUMNS) % CLUSTER_ROWS,
                             cluster / (CLUSTER_COLUMNS * CLUSTER_ROWS));

    const float2 grid    = float2(CLUSTER_COLUMNS, CLUSTER_ROWS);
    const float2 ndc_min = float2(cell.xy) / grid * 2.0 - 1.0;
    const float2 ndc_max = float2(cell.xy + 1u) / grid * 2.0 - 1.0;
    const float  near_z  = cluster_slice_start(cell.z, g_clusters.params);
    const float  far_z   = cluster_slice_start(cell.z + 1u, g_clusters.params);

    // The view space box around the cluster: its corners at both depths.
    float3 box_min = float3(1e30, 1e30, near_z);
    float3 box_max = float3(-1e30, -1e30, far_z);
    for (uint corner = 0; corner < 8; ++corner)
    {
        const float2 ndc = float2((corner & 1u) != 0u ? ndc_max.x : ndc_min.x,
                                  (corner & 2u) != 0u ? ndc_max.y : ndc_min.y);
        const float  z   = (corner & 4u) != 0u ? far_z : near_z;
        const float  w   = g_clusters.params.w != 0.0 ? 1.0 : z;
        const float2 xy  = (ndc - g_clusters.projection.zw) * w / g_clusters.projection.xy;
        box_min.xy = min(box_min.xy, xy);
        box_max.xy = max(box_max.xy, xy);
    }
    const float3 centre        = (box_min + box_max) * 0.5;
    const float  sphere_radius = length(box_max - box_min) * 0.5;

    const uint base  = cluster * CLUSTER_STRIDE;
    uint       count = 0;
    for (uint i = 0; i < g_clusters.light_count; ++i)
    {
        const uint      index    = g_clusters.first_light + i;
        const LightData light    = g_lights[index];
        const float3    position = mul(g_clusters.view, float4(light.position, 1.0)).xyz;
        // A little generous, so rounding never loses a light the surface shader would count.
        const float     radius   = light.radius * 1.01 + 1e-3;

        const float3 outside = max(box_min - position, 0.0) + max(position - box_max, 0.0);
        if (dot(outside, outside) > radius * radius)
        {
            continue;
        }
        if (light.type == LIGHT_RECT)
        {
            // One sided: nothing for a box wholly behind the rectangle's plane.
            const float3 normal = mul(g_clusters.view, float4(rect_normal(light), 0.0)).xyz;
            if (dot(centre - position, normal) + dot((box_max - box_min) * 0.5, abs(normal)) < -1e-3)
            {
                continue;
            }
        }
        if (light.type == LIGHT_SPOT)
        {
            const float3 axis      = normalize(mul(g_clusters.view, float4(light.direction, 0.0)).xyz);
            const float  cos_outer = -light.angle_offset / light.angle_scale;
            if (cone_misses(position, axis, radius, cos_outer - 1e-3, centre, sphere_radius * 1.01))
            {
                continue;
            }
        }
        if (count < CLUSTER_STRIDE - 1u)
        {
            g_cluster_output[base + 1u + count] = index;
        }
        ++count;
    }
    g_cluster_output[base] = count; // unclamped, so an overflow can be seen
}
