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

Texture3D<float4> g_lut : register(t3);
SamplerState      g_post_sampler : register(s0);

float3 encode_output(float3 colour, float2 pixel, float dither, float lut_strength)
{
#if !IG_PASSTHROUGH
    colour = linear_to_srgb(colour);
    if (lut_strength > 0.0)
    {
        uint width, height, depth;
        g_lut.GetDimensions(width, height, depth);
        // Texel centres hold the table's entries.
        float3 at = colour * ((float(width) - 1.0) / float(width)) + 0.5 / float(width);
        colour    = lerp(colour, g_lut.SampleLevel(g_post_sampler, at, 0.0).rgb, lut_strength);
    }
    colour += display_dither(pixel) * dither;
#endif
    return colour;
}
