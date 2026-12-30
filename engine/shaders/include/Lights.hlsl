// Fades every local light out at its radius (glTF KHR_lights_punctual).
float range_window(float distance, float radius)
{
    float x      = distance / max(radius, 1e-4);
    float window = saturate(1.0 - x * x * x * x);
    return window * window;
}

// Inverse square, windowed so that it reaches zero at the radius.
float distance_attenuation(float distance, float radius)
{
    return range_window(distance, radius) / max(distance * distance, 1e-4);
}

#ifdef IG_BINDINGS_HLSL // LightData
float3 rect_half_v(LightData light)
{
    return float3(light.angle_scale, light.angle_offset, light.edge_z);
}

// The side a rectangle light emits from.
float3 rect_normal(LightData light)
{
    return normalize(cross(light.direction, rect_half_v(light)));
}
#endif

// angle_scale and angle_offset are derived from the cone angles on the CPU.
float cone_attenuation(float3 spot_direction, float3 to_light, float angle_scale, float angle_offset)
{
    float a = saturate(dot(spot_direction, -to_light) * angle_scale + angle_offset);
    return a * a;
}

// The sizes in LightData.h.
#define CLUSTER_COLUMNS 16u
#define CLUSTER_ROWS    9u
#define CLUSTER_SLICES  24u
#define CLUSTER_STRIDE  256u

// params: where slicing starts, its scale, enabled, orthographic. Perspective slices are exponential after a first
// one that reaches from the eye to params.x; orthographic ones are even.
uint cluster_slice(float depth, float4 params)
{
    if (params.w != 0.0)
    {
        return (uint)clamp((depth - params.x) * params.y, 0.0, CLUSTER_SLICES - 1.0);
    }
    if (depth < params.x)
    {
        return 0u;
    }
    return min(1u + (uint)(log(depth / params.x) * params.y), CLUSTER_SLICES - 1u);
}

float cluster_slice_start(uint slice, float4 params)
{
    if (params.w != 0.0)
    {
        return params.x + slice / params.y;
    }
    return slice == 0u ? 0.0 : params.x * exp((slice - 1u) / params.y);
}

#ifdef IG_BINDINGS_HLSL
struct LightList
{
    uint base;
    uint count;
};

LightList punctual_lights(float3 world_pos)
{
    LightList list;
    list.base  = 0u;
    list.count = g_frame.num_punctual_lights;
    if (g_frame.cluster_params.z == 0.0)
    {
        return list;
    }
    float4 clip  = mul(g_frame.cluster_view_projection, float4(world_pos, 1.0));
    float2 uv    = saturate(clip.xy / clip.w * 0.5 + 0.5);
    uint2  tile  = min(uint2(uv * float2(CLUSTER_COLUMNS, CLUSTER_ROWS)),
                       uint2(CLUSTER_COLUMNS - 1u, CLUSTER_ROWS - 1u));
    float  depth = dot(g_frame.cluster_depth_plane.xyz, world_pos) + g_frame.cluster_depth_plane.w;
    uint   slice = cluster_slice(depth, g_frame.cluster_params);

    list.base  = ((slice * CLUSTER_ROWS + tile.y) * CLUSTER_COLUMNS + tile.x) * CLUSTER_STRIDE;
    list.count = min(g_light_clusters[list.base], CLUSTER_STRIDE - 1u);
    return list;
}

LightData punctual_light(LightList list, uint i)
{
    uint index = g_frame.num_directional_lights + i;
    if (g_frame.cluster_params.z != 0.0)
    {
        index = g_light_clusters[list.base + 1u + i];
    }
    return g_lights[index];
}
#endif
