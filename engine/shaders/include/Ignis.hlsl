#pragma pack_matrix(column_major)
#include "Bindings.hlsl"
#include "Media.hlsl"

// A material that writes its own colour gives it in nits to this, so exposure applies to it as to lit surfaces.
float3 ignis_expose(float3 colour)
{
    return colour * g_frame.pre_exposure;
}

// For an exposed colour a material writes itself: what reaches the camera through the air.
float3 ignis_apply_media(float3 colour, float3 world_pos)
{
    return apply_media(colour, world_pos);
}
