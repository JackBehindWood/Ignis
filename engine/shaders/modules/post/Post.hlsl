// Bloom, grading, vignette, the lookup table and dither.
struct PostParams
{
    float  bloom;    // the share of the image the spread light replaces
    float  vignette;
    float  contrast;
    float  saturation;
    float3 cone_scale; // white balance
    float  lut_strength;
    float3 lift;
    float  dither; // on or off
    float3 gamma;
    float  shown; // 1 in the view of the spread light alone
    float3 gain;
    float  _pad;
};
ConstantBuffer<PostParams> g_post : register(b0, IG_POST_SPACE0);
Texture2D<float4>          g_bloom : register(IG_POST_T0); // at half size; the image itself when there is none
Texture3D<float4>          g_lut : register(IG_POST_T1);
SamplerState               g_post_sampler : register(s0);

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

float3 post_spread(float3 hdr, float2 uv)
{
    if (g_post.bloom > 0.0 || g_post.shown == 1.0)
    {
        float3 spread = g_bloom.SampleLevel(g_post_sampler, uv, 0.0).rgb;
        return g_post.shown == 1.0 ? spread : lerp(hdr, spread, g_post.bloom);
    }
    return hdr;
}

float3 post_grade(float3 exposed, float2 uv)
{
    if (g_post.shown == 1.0)
    {
        return exposed;
    }
    return grade(exposed * vignette(uv, g_post.vignette), g_post.cone_scale, g_post.contrast, g_post.saturation,
                 g_post.lift, g_post.gamma, g_post.gain);
}

// Triangular noise of one code value either way, fixed per pixel, so smooth gradients do not band.
float display_dither(float2 pixel)
{
    float a = frac(52.9829189 * frac(dot(pixel, float2(0.06711056, 0.00583715))));
    float b = frac(52.9829189 * frac(dot(pixel + 47.0, float2(0.06711056, 0.00583715))));
    return (a + b - 1.0) / 255.0;
}

// Takes and returns a colour as the target stores it.
float3 post_encoded(float3 colour, float2 pixel)
{
    if (g_post.lut_strength > 0.0)
    {
        uint width, height, depth;
        g_lut.GetDimensions(width, height, depth);
        // Texel centres hold the table's entries.
        float3 at = colour * ((float(width) - 1.0) / float(width)) + 0.5 / float(width);
        colour    = lerp(colour, g_lut.SampleLevel(g_post_sampler, at, 0.0).rgb, g_post.lut_strength);
    }
    return colour + display_dither(pixel) * g_post.dither;
}
