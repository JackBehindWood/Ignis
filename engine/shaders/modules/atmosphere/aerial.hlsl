// What the air adds and keeps between the camera and a point: columns over the screen, slices along each ray.
#include "modules/atmosphere/Atmosphere.hlsl"

struct AerialView
{
    float4 forward;
    float4 right;
    float4 up;
    float4 range; // x: kilometres the last slice reaches
};

ConstantBuffer<Atmosphere> g_air           : register(b0, space8);
ConstantBuffer<AerialView> g_aerial        : register(b0, space10);
Texture2D<float4>          g_transmittance : register(t0, space9);
Texture2D<float4>          g_multiscatter  : register(t1, space9);
RWTexture3D<float4>        g_scattering    : register(u2, space9);
RWTexture3D<float4>        g_kept          : register(u3, space9);
SamplerState               g_ibl_sampler   : register(s0);

[numthreads(8, 8, 1)]
void CSMain(uint3 id : SV_DispatchThreadID)
{
    static const uint k_steps_per_slice = 2;

    uint width, height, slices;
    g_scattering.GetDimensions(width, height, slices);

    // The outer columns lie on the edges of the screen.
    float2 uv        = float2(id.xy) / float2(width - 1, height - 1);
    float2 ndc       = uv * float2(2.0, -2.0) + float2(-1.0, 1.0);
    float3 direction = normalize(g_aerial.forward.xyz + g_aerial.right.xyz * ndc.x + g_aerial.up.xyz * ndc.y);

    float3 origin     = float3(0.0, camera_radius(g_air), 0.0);
    float  cos_theta  = dot(direction, g_air.sun_direction);
    float  rayleigh_p = rayleigh_phase(cos_theta);
    float  mie_p      = mie_phase(cos_theta, g_air.mie_anisotropy);
    float  step       = g_aerial.range.x / float(slices * k_steps_per_slice);

    float3 light      = float3(0.0, 0.0, 0.0);
    float3 throughput = float3(1.0, 1.0, 1.0);
    for (uint slice = 0; slice < slices; ++slice)
    {
        for (uint i = 0; i < k_steps_per_slice; ++i)
        {
            float3 p      = origin + direction * ((float(slice * k_steps_per_slice + i) + 0.5) * step);
            float  radius = length(p);
            // The scene may reach under the ground the air stands on; it is as thick there as at the ground.
            float  r       = max(radius, k_ground_radius + 0.001);
            float  mu_sun  = dot(p, g_air.sun_direction) / radius;
            Medium medium  = sample_medium(g_air, r - k_ground_radius);
            float3 through = exp(-medium.extinction * step);

            float3 single = transmittance_to_sun(g_transmittance, g_ibl_sampler, r, mu_sun)
                            * (medium.rayleigh * rayleigh_p + medium.mie * mie_p);
            float3 many   = g_multiscatter.SampleLevel(g_ibl_sampler, multiscatter_uv(r, mu_sun), 0.0).rgb
                          * (medium.rayleigh + medium.mie);

            light += throughput * (single + many) * (1.0 - through) / max(medium.extinction, 1e-7);
            throughput *= through;
        }
        uint3 texel         = uint3(id.xy, slice);
        g_scattering[texel] = float4(light * g_air.sun_illuminance, 1.0);
        g_kept[texel]       = float4(throughput, 1.0);
    }
}
