#pragma once

#include "Ignis/Math/Math.h"

#include <cstdint>

namespace Ignis
{

inline constexpr uint32_t k_max_directional_lights = 4;
inline constexpr uint32_t k_max_point_lights       = 64;
inline constexpr uint32_t k_max_spot_lights        = 32;
inline constexpr uint32_t k_shadow_cascades        = 4;
inline constexpr uint32_t k_max_local_shadows      = 32;

struct GPUDirectionalLight
{
    Math::Vec3f direction;
    float       intensity    = 1.0f;
    Math::Vec3f color        = {1.0f, 1.0f, 1.0f};
    int32_t     shadow_index = -1; // -1: none
};
static_assert(sizeof(GPUDirectionalLight) == 32);

struct GPUPointLight
{
    Math::Vec3f position;
    float       radius       = 10.0f;
    Math::Vec3f color        = {1.0f, 1.0f, 1.0f};
    float       intensity    = 1.0f;
    int32_t     shadow_index = -1;
    float       _pad[3]      = {};
};
static_assert(sizeof(GPUPointLight) == 48);

struct GPUSpotLight
{
    Math::Vec3f position;
    float       radius       = 10.0f;
    Math::Vec3f color        = {1.0f, 1.0f, 1.0f};
    float       intensity    = 1.0f;
    Math::Vec3f direction    = {0.0f, -1.0f, 0.0f};
    float       angle_scale  = 1.0f;
    float       angle_offset = 0.0f;
    int32_t     shadow_index = -1;
    float       _pad[2]      = {};
};
static_assert(sizeof(GPUSpotLight) == 64);

struct GPUShadowView
{
    Math::Mat4f view_projection;
    Math::Vec4f atlas_rect; // offset and size in atlas uv
    Math::Vec4f params;     // x: texel size in world units (per unit distance when y is set)
};
static_assert(sizeof(GPUShadowView) == 96);

} // namespace Ignis
