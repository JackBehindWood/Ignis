#include "igpch.h"
#include "Atmosphere.h"

namespace Ignis
{

AtmosphereParams make_atmosphere_params(const AtmosphereSettings& settings)
{
    AtmosphereParams air;
    air.rayleigh_scattering = Math::Vec3f{5.802e-3f, 13.558e-3f, 33.1e-3f} * settings.rayleigh_scale;
    air.mie_scattering      = 3.996e-3f * settings.mie_scale;
    air.mie_absorption      = 4.4e-3f * settings.mie_scale;
    air.ozone_absorption    = Math::Vec3f{0.650e-3f, 1.881e-3f, 0.085e-3f} * settings.ozone_scale;
    air.ground_albedo       = settings.ground_albedo;
    air.mie_anisotropy      = Math::clamp(settings.mie_anisotropy, 0.0f, 0.99f);
    air.sun_angular_radius  = Math::radians(Math::max(settings.sun_disc_angle, 0.0f)) * 0.5f;
    return air;
}

Math::Vec3f transmittance_to_space(const AtmosphereParams& air, float altitude, float cos_zenith)
{
    constexpr int k_steps = 40;

    const float r = k_ground_radius + Math::clamp(altitude, 0.0f, k_top_radius - k_ground_radius);
    const float b = r * cos_zenith;
    if (cos_zenith < 0.0f && b * b >= r * r - k_ground_radius * k_ground_radius)
    {
        return Math::Vec3f::zero();
    }
    const float length = -b + Math::sqrt(Math::max(0.0f, b * b - r * r + k_top_radius * k_top_radius));
    const float step   = length / k_steps;

    float rayleigh = 0.0f, mie = 0.0f, ozone = 0.0f;
    for (int i = 0; i < k_steps; ++i)
    {
        const float t = (static_cast<float>(i) + 0.5f) * step;
        const float h = Math::sqrt(r * r + t * t + 2.0f * b * t) - k_ground_radius;
        rayleigh += Math::exp(-h / 8.0f) * step;
        mie += Math::exp(-h / 1.2f) * step;
        ozone += Math::max(0.0f, 1.0f - Math::abs(h - 25.0f) / 15.0f) * step;
    }
    const float       haze  = (air.mie_scattering + air.mie_absorption) * mie;
    const Math::Vec3f depth = air.rayleigh_scattering * rayleigh + air.ozone_absorption * ozone;
    return {Math::exp(-depth.x - haze), Math::exp(-depth.y - haze), Math::exp(-depth.z - haze)};
}

Math::Vec3f sun_tint(const AtmosphereParams& air, const Math::Vec3f& toward_sun)
{
    const float size    = Math::max(Math::sin(air.sun_angular_radius), 1e-4f);
    const float t       = Math::clamp((toward_sun.y + size) / (2.0f * size), 0.0f, 1.0f);
    const float visible = t * t * (3.0f - 2.0f * t);
    if (visible <= 0.0f)
    {
        return Math::Vec3f::zero();
    }
    return transmittance_to_space(air, 0.0f, Math::max(toward_sun.y, 0.0f)) * visible;
}

} // namespace Ignis
