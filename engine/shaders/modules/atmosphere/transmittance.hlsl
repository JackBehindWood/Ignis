#include "modules/atmosphere/Atmosphere.hlsl"

ConstantBuffer<Atmosphere> g_air    : register(b0, space8);
RWTexture2D<float4>        g_output : register(u0, space9);

[numthreads(8, 8, 1)]
void CSMain(uint3 id : SV_DispatchThreadID)
{
    static const int k_steps = 40;

    float r, mu;
    transmittance_parameters((float2(id.xy) + 0.5) / k_transmittance_size, r, mu);

    float  step  = distance_to_top(r, mu) / k_steps;
    float3 depth = float3(0.0, 0.0, 0.0);
    for (int i = 0; i < k_steps; ++i)
    {
        float t = (i + 0.5) * step;
        depth += sample_medium(g_air, sqrt(r * r + t * t + 2.0 * r * mu * t) - k_ground_radius).extinction * step;
    }
    g_output[id.xy] = float4(exp(-depth), 1.0);
}
