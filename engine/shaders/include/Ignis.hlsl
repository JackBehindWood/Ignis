#pragma pack_matrix(column_major)
#include "Bindings.hlsl"

// A material that writes its own colour gives it in nits to this, so exposure applies to it as to lit surfaces.
float3 ignis_expose(float3 colour)
{
    return colour * g_frame.pre_exposure;
}
