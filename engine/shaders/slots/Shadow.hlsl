// Basic shadows, what there is without a module: a fixed 3x3 filter, and cascades that meet at a hard edge.
float filter_shadow(Texture2D<float> atlas, ShadowView view, ShadowSample at, float3 world_pos, float3 N, uint2 pixel)
{
    return shadow_fixed_pcf(atlas, view, at);
}

float directional_shadow(int shadow_index, float3 world_pos, float3 N, float3 L, uint2 pixel)
{
    if (shadow_index < 0)
    {
        return 1.0;
    }
    uint cascade = shadow_cascade(world_pos);
    if (cascade >= g_frame.num_cascades)
    {
        return 1.0;
    }
    return cascade_shadow(cascade, world_pos, N, L, pixel);
}

float sun_visibility_in_air(uint cascade, float3 world_pos)
{
    return cascade < g_frame.num_cascades ? shadow_tap(g_shadow_cascades, cascade, world_pos) : 1.0;
}

float local_visibility_in_air(int index, float3 world_pos)
{
    return lerp(1.0, shadow_tap(g_shadow_local, index, world_pos), g_shadow_views[index].params.z);
}

float contact_visibility(float3 world_pos, uint2 pixel)
{
    return 1.0;
}

bool paged_local_shadow(uint view, float3 world_pos, float3 N, float source, uint2 pixel, out float lit)
{
    lit = 1.0;
    return false;
}
