#include "Atmosphere.hlsl"

ConstantBuffer<Atmosphere> g_air           : register(b0, space8);
Texture2D<float4>          g_transmittance : register(t0, space9);
Texture2D<float4>          g_multiscatter  : register(t1, space9);
RWTexture2D<float4>        g_output        : register(u2, space9);
SamplerState               g_ibl_sampler   : register(s0);

[numthreads(8, 8, 1)]
void CSMain(uint3 id : SV_DispatchThreadID)
{
    static const int k_steps = 32;

    float r = camera_radius(g_air);
    float mu, cos_azimuth;
    sky_view_parameters((float2(id.xy) + 0.5) / k_sky_view_size, r, mu, cos_azimuth);

    // A frame around the zenith with the sun in the xy plane.
    float  mu_sun     = g_air.sun_direction.y;
    float3 sun        = float3(sqrt(saturate(1.0 - mu_sun * mu_sun)), mu_sun, 0.0);
    float  sine       = sqrt(saturate(1.0 - mu * mu));
    float3 direction  = float3(sine * cos_azimuth, mu, sine * sqrt(saturate(1.0 - cos_azimuth * cos_azimuth)));
    float3 origin     = float3(0.0, r, 0.0);
    float  cos_theta  = dot(direction, sun);
    float  g          = g_air.mie_anisotropy;
    float  rayleigh_p = 3.0 / (16.0 * k_pi) * (1.0 + cos_theta * cos_theta);
    float  mie_p      = 3.0 / (8.0 * k_pi) * ((1.0 - g * g) * (1.0 + cos_theta * cos_theta))
                  / ((2.0 + g * g) * pow(abs(1.0 + g * g - 2.0 * g * cos_theta), 1.5));

    bool   ground     = hits_ground(r, mu);
    float  step       = (ground ? distance_to_ground(r, mu) : distance_to_top(r, mu)) / k_steps;
    float3 light      = float3(0.0, 0.0, 0.0);
    float3 throughput = float3(1.0, 1.0, 1.0);
    for (int i = 0; i < k_steps; ++i)
    {
        float3 p       = origin + direction * ((i + 0.5) * step);
        float  height  = length(p);
        float  mu_here = dot(p, sun) / height;
        Medium medium  = sample_medium(g_air, height - k_ground_radius);
        float3 through = exp(-medium.extinction * step);

        float3 single = transmittance_to_sun(g_transmittance, g_ibl_sampler, height, mu_here)
                        * (medium.rayleigh * rayleigh_p + medium.mie * mie_p);
        float3 many   = g_multiscatter.SampleLevel(g_ibl_sampler, multiscatter_uv(height, mu_here), 0.0).rgb
                      * (medium.rayleigh + medium.mie);

        light += throughput * (single + many) * (1.0 - through) / max(medium.extinction, 1e-7);
        throughput *= through;
    }
    if (ground)
    {
        float3 normal = normalize(origin + direction * (step * k_steps));
        float  lit    = dot(normal, sun);
        light += throughput * transmittance_to_sun(g_transmittance, g_ibl_sampler, k_ground_radius + 0.001, lit)
                 * saturate(lit) * g_air.ground_albedo / k_pi;
    }
    g_output[id.xy] = float4(light * g_air.sun_illuminance, 1.0);
}
