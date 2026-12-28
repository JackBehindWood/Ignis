// The last step of every post chain: display colour to what the target stores.
// Include Tonemap.hlsl first.
#pragma once

// Triangular noise of one code value either way, fixed per pixel, so smooth gradients do not band.
float display_dither(float2 pixel)
{
    float a = frac(52.9829189 * frac(dot(pixel, float2(0.06711056, 0.00583715))));
    float b = frac(52.9829189 * frac(dot(pixel + 47.0, float2(0.06711056, 0.00583715))));
    return (a + b - 1.0) / 255.0;
}

float3 encode_output(float3 colour, float2 pixel, float dither)
{
#if !IG_PASSTHROUGH
    colour = linear_to_srgb(colour);
    colour += display_dither(pixel) * dither;
#endif
    return colour;
}
