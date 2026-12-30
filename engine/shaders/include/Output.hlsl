// The last step of every post chain: display colour to what the target stores.
// Include Tonemap.hlsl first.
#pragma once
#include "slots/Post.hlsl"

float3 encode_output(float3 colour, float2 pixel)
{
#if !IG_PASSTHROUGH
    colour = post_encoded(linear_to_srgb(colour), pixel);
#endif
    return colour;
}
