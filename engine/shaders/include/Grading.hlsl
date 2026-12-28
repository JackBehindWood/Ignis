// Grading of exposed, linear scene colour, before the tonemapper. Every control leaves the colour alone at its default.
#pragma once

// Scales the eye's three cone responses, which moves the white point the way a camera's white balance does.
float3 white_balance(float3 colour, float3 cone_scale)
{
    const float3x3 to_cones   = float3x3(0.390405, 0.549941, 0.00892632, 0.0708416, 0.963172, 0.00135775, 0.0231082,
                                         0.128021, 0.936245);
    const float3x3 from_cones = float3x3(2.85847, -1.62879, -0.0248910, -0.210182, 1.15820, 0.000324281, -0.0418120,
                                         -0.118169, 1.06867);
    return max(mul(from_cones, mul(to_cones, colour) * cone_scale), 0.0);
}

float3 grade(float3 colour, float3 cone_scale, float contrast, float saturation, float3 lift, float3 gamma,
             float3 gain)
{
    if (any(cone_scale != 1.0))
    {
        colour = white_balance(colour, cone_scale);
    }
    if (contrast != 1.0)
    {
        // About middle grey, evenly in stops.
        colour = 0.18 * pow(max(colour, 0.0) / 0.18, contrast);
    }
    if (saturation != 1.0)
    {
        float luma = dot(colour, float3(0.2126, 0.7152, 0.0722));
        colour     = max(luma + (colour - luma) * saturation, 0.0);
    }
    if (any(lift != 0.0) || any(gain != 1.0))
    {
        colour = max(colour * gain + lift, 0.0);
    }
    if (any(gamma != 1.0))
    {
        colour = pow(max(colour, 0.0), 1.0 / max(gamma, 0.01));
    }
    return colour;
}

// Darkens towards the corners; uv runs from 0 to 1 across the image.
float vignette(float2 uv, float strength)
{
    float2 away = (uv - 0.5) * 2.0;
    return 1.0 - strength * smoothstep(0.3, 1.6, dot(away, away));
}
