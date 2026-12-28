#pragma once

#include <numbers>

// Light and exposure in physical units: directional light in lux, other lights in lumens, emissive and skies in nits.
namespace Ignis::Photometry
{

// What one old, unitless step of a directional light, emissive or sky is worth.
inline constexpr float k_legacy_scale = 10000.0f;
// The EV100 an old exposure of zero becomes: log2(k_legacy_scale / 1.2).
inline constexpr float k_default_ev100 = 13.024678f;

constexpr float legacy_lux(float value)
{
    return value * k_legacy_scale;
}

constexpr float legacy_nits(float value)
{
    return value * k_legacy_scale;
}

constexpr float legacy_point_lumens(float value)
{
    return value * k_legacy_scale * 4.0f * std::numbers::pi_v<float>;
}

// A spot's cone narrows where its light goes, not how bright it is there.
constexpr float legacy_spot_lumens(float value)
{
    return value * k_legacy_scale * std::numbers::pi_v<float>;
}

constexpr float legacy_rect_lumens(float value)
{
    return value * k_legacy_scale * std::numbers::pi_v<float>;
}

constexpr float ev100_from_legacy_exposure(float exposure)
{
    return k_default_ev100 - exposure;
}

// The exposure as a power of two: scene radiance times 2^this is what the tonemapper takes.
inline constexpr float k_ev100_to_exposure_offset = 0.2630344f; // log2(1.2)

constexpr float exposure_from_ev100(float ev100)
{
    return -(ev100 + k_ev100_to_exposure_offset);
}

} // namespace Ignis::Photometry
