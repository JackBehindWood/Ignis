// Hillaire 2020, "A Scalable and Production Ready Sky and Atmosphere Rendering Technique". Distances in km.
#ifndef IG_ATMOSPHERE_HLSL
#define IG_ATMOSPHERE_HLSL

static const float k_ground_radius = 6360.0;
static const float k_top_radius    = 6460.0;
static const float k_pi            = 3.14159265;

// Mirrors AtmosphereParams.
struct Atmosphere
{
    float3 rayleigh_scattering;
    float  mie_scattering;
    float3 ozone_absorption;
    float  mie_absorption;
    float3 ground_albedo;
    float  mie_anisotropy;
    float3 sun_direction;
    float  sun_angular_radius;
    float3 sun_illuminance;
    float  camera_altitude;
};

struct Medium
{
    float3 rayleigh;
    float  mie;
    float3 extinction;
};

Medium sample_medium(Atmosphere air, float altitude)
{
    float  rayleigh = exp(-altitude / 8.0);
    float  mie      = exp(-altitude / 1.2);
    float  ozone    = max(0.0, 1.0 - abs(altitude - 25.0) / 15.0);
    Medium m;
    m.rayleigh   = air.rayleigh_scattering * rayleigh;
    m.mie        = air.mie_scattering * mie;
    m.extinction = m.rayleigh + (air.mie_scattering + air.mie_absorption) * mie + air.ozone_absorption * ozone;
    return m;
}

bool hits_ground(float r, float mu)
{
    return mu < 0.0 && r * r * (mu * mu - 1.0) + k_ground_radius * k_ground_radius >= 0.0;
}

float distance_to_top(float r, float mu)
{
    return max(0.0, -r * mu + sqrt(max(0.0, r * r * (mu * mu - 1.0) + k_top_radius * k_top_radius)));
}

float distance_to_ground(float r, float mu)
{
    return max(0.0, -r * mu - sqrt(max(0.0, r * r * (mu * mu - 1.0) + k_ground_radius * k_ground_radius)));
}

// Puts the ends of a table's range on its outermost texel centres.
float unit_to_uv(float x, float size)
{
    return 0.5 / size + x * (1.0 - 1.0 / size);
}

float uv_to_unit(float u, float size)
{
    return (u - 0.5 / size) / (1.0 - 1.0 / size);
}

static const float2 k_transmittance_size = float2(256.0, 64.0);
static const float2 k_multiscatter_size  = float2(32.0, 32.0);

float2 transmittance_uv(float r, float mu)
{
    float h     = sqrt(k_top_radius * k_top_radius - k_ground_radius * k_ground_radius);
    float rho   = sqrt(max(0.0, r * r - k_ground_radius * k_ground_radius));
    float d     = distance_to_top(r, mu);
    float d_min = k_top_radius - r;
    float d_max = rho + h;
    return float2(unit_to_uv((d - d_min) / (d_max - d_min), k_transmittance_size.x),
                  unit_to_uv(rho / h, k_transmittance_size.y));
}

void transmittance_parameters(float2 uv, out float r, out float mu)
{
    float x_mu  = uv_to_unit(uv.x, k_transmittance_size.x);
    float x_r   = uv_to_unit(uv.y, k_transmittance_size.y);
    float h     = sqrt(k_top_radius * k_top_radius - k_ground_radius * k_ground_radius);
    float rho   = h * x_r;
    r           = sqrt(rho * rho + k_ground_radius * k_ground_radius);
    float d_min = k_top_radius - r;
    float d     = d_min + x_mu * (rho + h - d_min);
    mu          = d == 0.0 ? 1.0 : clamp((h * h - rho * rho - d * d) / (2.0 * r * d), -1.0, 1.0);
}

float3 transmittance_to_sun(Texture2D<float4> table, SamplerState smp, float r, float mu)
{
    if (hits_ground(r, mu))
    {
        return float3(0.0, 0.0, 0.0);
    }
    return table.SampleLevel(smp, transmittance_uv(r, mu), 0.0).rgb;
}

float2 multiscatter_uv(float r, float mu_sun)
{
    return float2(unit_to_uv(saturate(mu_sun * 0.5 + 0.5), k_multiscatter_size.x),
                  unit_to_uv(saturate((r - k_ground_radius) / (k_top_radius - k_ground_radius)),
                             k_multiscatter_size.y));
}

#endif
