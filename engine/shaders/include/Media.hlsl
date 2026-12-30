// Everything in the air between the camera and a surface. Include Bindings.hlsl first.
#ifndef IG_MEDIA_HLSL
#define IG_MEDIA_HLSL

struct Media
{
    float3 transmittance;
    float3 inscatter; // pre-exposed
};

// The media slot: media_to, media_transmittance, remove_media, fog_over_sky_light and fog_glow, or clear air.
#include "slots/Media.hlsl"

// The light leaving a surface, as the camera receives it.
float3 apply_media(float3 colour, float3 world_pos)
{
    Media media = media_to(world_pos);
    return colour * media.transmittance + media.inscatter;
}

#endif
