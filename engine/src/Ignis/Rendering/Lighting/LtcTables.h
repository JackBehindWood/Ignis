#pragma once

#include <cstdint>

namespace Ignis
{

// RGBA16Float texels, roughness along x and sqrt(1 - NdotV) along y.
inline constexpr uint32_t k_ltc_size = 64;

extern const uint16_t k_ltc_matrix[k_ltc_size * k_ltc_size * 4];    // the inverse matrix
extern const uint16_t k_ltc_amplitude[k_ltc_size * k_ltc_size * 4]; // magnitude, Fresnel, 0, clipped sphere

} // namespace Ignis
