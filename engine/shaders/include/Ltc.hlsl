// Linearly transformed cosines (Heitz et al. 2016), with the rational edge integral and the horizon-clipped sphere
// of Hill and Heitz. The tables are in LtcTables.cpp, with their licence.
float2 ltc_uv(float2 p)
{
    return p * (63.0 / 64.0) + 0.5 / 64.0;
}

// The tangent frame the table is fitted in: V in the xz plane. Looking straight down N, any tangent does.
float3x3 ltc_basis(float3 N, float3 V)
{
    float3 T = V - N * dot(V, N);
    if (dot(T, T) < 1e-8)
    {
        T = abs(N.x) < 0.9 ? float3(1.0, 0.0, 0.0) - N * N.x : float3(0.0, 1.0, 0.0) - N * N.y;
    }
    T = normalize(T);
    return float3x3(T, cross(N, T), N);
}

float3 ltc_edge(float3 a, float3 b)
{
    float x     = dot(a, b);
    float y     = abs(x);
    float v     = (0.8543985 + (0.4965155 + 0.0145206 * y) * y) / (3.4175940 + (4.1616724 + y) * y);
    float theta = x > 0.0 ? v : 0.5 * rsqrt(max(1.0 - x * x, 1e-7)) - v;
    return cross(a, b) * theta;
}

// The part of the cosine hemisphere, 0 to 1, that the quad covers once `to_local` has been applied to it.
float ltc_form_factor(float3 p0, float3 p1, float3 p2, float3 p3, float3x3 to_local)
{
    float3 a = normalize(mul(to_local, p0));
    float3 b = normalize(mul(to_local, p1));
    float3 c = normalize(mul(to_local, p2));
    float3 d = normalize(mul(to_local, p3));

    float3 sum    = ltc_edge(a, b) + ltc_edge(b, c) + ltc_edge(c, d) + ltc_edge(d, a);
    float  size = length(sum);
    if (size < 1e-7)
    {
        return 0.0;
    }
    float2 uv = ltc_uv(float2(sum.z / size * 0.5 + 0.5, size));
    return size * g_ltc_amplitude.SampleLevel(g_ibl_sampler, uv, 0.0).w;
}
