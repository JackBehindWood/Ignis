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

float rayleigh_phase(float cos_theta)
{
    return 3.0 / (16.0 * k_pi) * (1.0 + cos_theta * cos_theta);
}

// Cornette-Shanks.
float mie_phase(float cos_theta, float g)
{
    return 3.0 / (8.0 * k_pi) * ((1.0 - g * g) * (1.0 + cos_theta * cos_theta))
           / ((2.0 + g * g) * pow(abs(1.0 + g * g - 2.0 * g * cos_theta), 1.5));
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

static const float2 k_sky_view_size = float2(192.0, 108.0);

float camera_radius(Atmosphere air)
{
    return k_ground_radius + clamp(air.camera_altitude, 0.001, k_top_radius - k_ground_radius - 1.0);
}

// The sky view table is over the angle from the zenith, with most rows at the horizon, and the azimuth away from
// the sun; the sky mirrors in the sun's vertical plane.
void sky_view_parameters(float2 uv, float r, out float cos_zenith, out float cos_azimuth)
{
    float beta    = acos(sqrt(r * r - k_ground_radius * k_ground_radius) / r);
    float horizon = k_pi - beta;
    float v       = uv_to_unit(uv.y, k_sky_view_size.y);
    float angle;
    if (v < 0.5)
    {
        float c = 1.0 - 2.0 * v;
        angle   = horizon * (1.0 - c * c);
    }
    else
    {
        float c = 2.0 * v - 1.0;
        angle   = horizon + beta * c * c;
    }
    float u     = uv_to_unit(uv.x, k_sky_view_size.x);
    cos_zenith  = cos(angle);
    cos_azimuth = 1.0 - 2.0 * u * u;
}

float2 sky_view_uv(float r, float cos_zenith, float cos_azimuth)
{
    float beta    = acos(sqrt(r * r - k_ground_radius * k_ground_radius) / r);
    float horizon = k_pi - beta;
    float angle   = acos(clamp(cos_zenith, -1.0, 1.0));
    float v       = angle < horizon ? 0.5 * (1.0 - sqrt(saturate(1.0 - angle / horizon)))
                                    : 0.5 + 0.5 * sqrt(saturate((angle - horizon) / beta));
    float u       = sqrt(saturate(0.5 - 0.5 * cos_azimuth));
    return float2(unit_to_uv(u, k_sky_view_size.x), unit_to_uv(v, k_sky_view_size.y));
}

// The sky without the sun's disc, towards a world direction.
float3 sky_view_radiance(Atmosphere air, Texture2D<float4> table, SamplerState smp, float3 direction)
{
    float2 flat_direction = direction.xz;
    float2 flat_sun       = air.sun_direction.xz;
    float  lengths        = length(flat_direction) * length(flat_sun);
    float  cos_azimuth    = lengths > 1e-5 ? dot(flat_direction, flat_sun) / lengths : 1.0;
    return table.SampleLevel(smp, sky_view_uv(camera_radius(air), direction.y, cos_azimuth), 0.0).rgb;
}

#endif
