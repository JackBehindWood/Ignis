#include "modules/atmosphere/Atmosphere.hlsl"

ConstantBuffer<Atmosphere> g_air           : register(b0, space8);
Texture2D<float4>          g_transmittance : register(t0, space9);
RWTexture2D<float4>        g_output        : register(u1, space9);
SamplerState               g_ibl_sampler   : register(s0);

static const int k_directions = 8; // squared
static const int k_steps      = 20;

// Light of one bounce towards a point, with an isotropic phase and a sun of illuminance 1, and the share of an
// isotropic unit of light that the path would scatter again.
void integrate(float3 origin, float3 direction, float3 sun, out float3 light, out float3 transfer)
{
    float r      = length(origin);
    float mu     = dot(origin, direction) / r;
    bool  ground = hits_ground(r, mu);
    float step   = (ground ? distance_to_ground(r, mu) : distance_to_top(r, mu)) / k_steps;

    light             = float3(0.0, 0.0, 0.0);
    transfer          = float3(0.0, 0.0, 0.0);
    float3 throughput = float3(1.0, 1.0, 1.0);
    for (int i = 0; i < k_steps; ++i)
    {
        float3 p          = origin + direction * ((i + 0.5) * step);
        float  height     = length(p);
        Medium medium     = sample_medium(g_air, height - k_ground_radius);
        float3 scattering = medium.rayleigh + medium.mie;
        float3 through    = exp(-medium.extinction * step);
        float3 weight     = throughput * (1.0 - through) / max(medium.extinction, 1e-7);
        float3 lit        = transmittance_to_sun(g_transmittance, g_ibl_sampler, height, dot(p, sun) / height);

        light += weight * scattering * lit / (4.0 * k_pi);
        transfer += weight * scattering;
        throughput *= through;
    }
    if (ground)
    {
        float3 p      = origin + direction * (step * k_steps);
        float3 normal = normalize(p);
        float  mu_sun = dot(normal, sun);
        float3 lit    = transmittance_to_sun(g_transmittance, g_ibl_sampler, k_ground_radius + 0.001, mu_sun);
        light += throughput * lit * saturate(mu_sun) * g_air.ground_albedo / k_pi;
    }
}

[numthreads(8, 8, 1)]
void CSMain(uint3 id : SV_DispatchThreadID)
{
    float2 uv     = (float2(id.xy) + 0.5) / k_multiscatter_size;
    float  mu_sun = uv_to_unit(uv.x, k_multiscatter_size.x) * 2.0 - 1.0;
    float  r      = k_ground_radius
              + clamp(uv_to_unit(uv.y, k_multiscatter_size.y), 0.0001, 0.999) * (k_top_radius - k_ground_radius);
    float3 origin = float3(0.0, r, 0.0);
    float3 sun    = float3(sqrt(saturate(1.0 - mu_sun * mu_sun)), mu_sun, 0.0);

    float3 light    = float3(0.0, 0.0, 0.0);
    float3 transfer = float3(0.0, 0.0, 0.0);
    for (int i = 0; i < k_directions; ++i)
    {
        for (int j = 0; j < k_directions; ++j)
        {
            float  y         = 1.0 - 2.0 * (i + 0.5) / k_directions;
            float  phi       = 2.0 * k_pi * (j + 0.5) / k_directions;
            float  s         = sqrt(saturate(1.0 - y * y));
            float3 direction = float3(s * cos(phi), y, s * sin(phi));
            float3 one_light, one_transfer;
            integrate(origin, direction, sun, one_light, one_transfer);
            light += one_light;
            transfer += one_transfer;
        }
    }
    light /= k_directions * k_directions;
    transfer /= k_directions * k_directions;
    // Every further bounce, as a geometric series.
    g_output[id.xy] = float4(light / (1.0 - transfer), 1.0);
}
