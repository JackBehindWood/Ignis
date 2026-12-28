#pragma pack_matrix(column_major)
#include "Bindings.hlsl"

// A material that writes its own colour passes it through this, so exposure applies to it as it does to lit surfaces.
float3 ignis_expose(float3 colour)
{
    return colour * g_frame.pre_exposure;
}
