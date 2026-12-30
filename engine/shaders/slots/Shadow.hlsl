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

float contact_visibility(float3 world_pos, uint2 pixel)
{
    return 1.0;
}
