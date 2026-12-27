float3 aces_filmic(float3 x)
{
    const float a = 2.51;
    const float b = 0.03;
    const float c = 2.43;
    const float d = 0.59;
    const float e = 0.14;
    return saturate((x * (a * x + b)) / (x * (c * x + d) + e));
}

float3 linear_to_srgb(float3 x)
{
    float3 low  = x * 12.92;
    float3 high = 1.055 * pow(abs(x), 1.0 / 2.4) - 0.055;
    return select(x <= 0.0031308, low, high);
}
