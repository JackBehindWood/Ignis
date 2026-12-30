// The air and fog in front of the camera. Mirrors AirConstants.
#ifndef IG_AIR_HLSL
#define IG_AIR_HLSL

#include "Fog.hlsl"

struct Air
{
    Fog   fog;
    float aerial_inverse_range; // one over the metres the air volumes reach; zero without them
};
ConstantBuffer<Air> g_air : register(b0, IG_MEDIA_SPACE0);

#endif
