float3 aces_filmic(float3 x)
{
    const float a = 2.51;
    const float b = 0.03;
    const float c = 2.43;
    const float d = 0.59;
    const float e = 0.14;
    return saturate((x * (a * x + b)) / (x * (c * x + d) + e));
}

// Khronos PBR Neutral, from github.com/KhronosGroup/ToneMapping (CC-BY-4.0): colours below the shoulder
// keep their value apart from a small toe.
float3 pbr_neutral(float3 colour)
{
    const float start        = 0.8 - 0.04;
    const float desaturation = 0.15;

    float x      = min(colour.r, min(colour.g, colour.b));
    float offset = x < 0.08 ? x - 6.25 * x * x : 0.04;
    colour -= offset;

    float peak = max(colour.r, max(colour.g, colour.b));
    if (peak < start)
    {
        return saturate(colour);
    }
    float d        = 1.0 - start;
    float new_peak = 1.0 - d * d / (peak + d - start);
    colour *= new_peak / peak;

    float g = 1.0 - 1.0 / (desaturation * (peak - new_peak) + 1.0);
    return saturate(lerp(colour, float3(new_peak, new_peak, new_peak), g));
}

static const uint k_look_punchy = 1;
static const uint k_look_golden = 2;

// AgX as in Filament's ToneMapper.cpp (Apache 2.0): a log curve in a narrowed Rec.2020, linear in and out.
float3 agx(float3 colour, uint look)
{
    const float3x3 to_rec2020   = float3x3(0.6274, 0.3293, 0.0433, 0.0691, 0.9195, 0.0113, 0.0164, 0.0880, 0.8956);
    const float3x3 from_rec2020 = float3x3(1.6605, -0.5876, -0.0728, -0.1246, 1.1329, -0.0083, -0.0182, -0.1006, 1.1187);
    const float3x3 inset        = float3x3(0.856627153315983, 0.0951212405381588, 0.0482516061458583,
                                           0.137318972929847, 0.761241990602591, 0.101439036467562,
                                           0.11189821299995, 0.0767994186031903, 0.811302368396859);
    const float3x3 outset       = float3x3(1.1271005818144368, -0.11060664309660323, -0.016493938717834573,
                                           -0.1413297634984383, 1.157823702216272, -0.016493938717834257,
                                           -0.14132976349843826, -0.11060664309660294, 1.2519364065950405);
    const float    min_ev       = -12.47393;
    const float    max_ev       = 4.026069;

    float3 v = mul(inset, mul(to_rec2020, max(colour, 0.0)));
    v        = saturate((log2(max(v, 1e-10)) - min_ev) / (max_ev - min_ev));

    float3 v2 = v * v;
    float3 v4 = v2 * v2;
    float3 v6 = v4 * v2;
    v         = -17.86 * v6 * v + 78.01 * v6 - 126.7 * v4 * v + 92.06 * v4 - 28.72 * v2 * v + 4.361 * v2 -
        0.1718 * v + 0.002857;

    if (look != 0)
    {
        float3 slope      = look == k_look_golden ? float3(1.0, 0.9, 0.5) : float3(1.0, 1.0, 1.0);
        float  power      = look == k_look_golden ? 0.8 : 1.35;
        float  saturation = look == k_look_golden ? 1.3 : 1.4;
        v                 = pow(max(v * slope, 0.0), power);
        float luma        = dot(v, float3(0.2126, 0.7152, 0.0722));
        v                 = luma + saturation * (v - luma);
    }

    v = pow(max(mul(outset, v), 0.0), 2.2);
    return saturate(mul(from_rec2020, v));
}

static const uint k_tonemap_pbr_neutral = 1;
static const uint k_tonemap_agx         = 2;

float3 tonemap(float3 colour, uint tonemapper, uint look)
{
    if (tonemapper == k_tonemap_agx)
    {
        return agx(colour, look);
    }
    return tonemapper == k_tonemap_pbr_neutral ? pbr_neutral(colour) : aces_filmic(colour);
}

float3 linear_to_srgb(float3 x)
{
    float3 low  = x * 12.92;
    float3 high = 1.055 * pow(abs(x), 1.0 / 2.4) - 0.055;
    return select(x <= 0.0031308, low, high);
}
