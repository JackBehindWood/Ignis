#pragma once

#include "Ignis/Math/Math.h"

#include <cstdint>

namespace Ignis
{

inline constexpr uint32_t k_max_directional_lights = 4;
// Point, spot and rectangle lights together, per view, after frustum culling.
inline constexpr uint32_t k_max_punctual_lights = 4096;
// The view frustum cut into screen tiles and depth slices; the sizes are repeated in Lights.hlsl.
inline constexpr uint32_t k_cluster_columns        = 16;
inline constexpr uint32_t k_cluster_rows           = 9;
inline constexpr uint32_t k_cluster_slices         = 24;
inline constexpr uint32_t k_cluster_count          = k_cluster_columns * k_cluster_rows * k_cluster_slices;
inline constexpr uint32_t k_cluster_stride         = 256; // the count, then the light indices
inline constexpr uint32_t k_max_lights_per_cluster = k_cluster_stride - 1;
inline constexpr uint32_t k_shadow_cascades        = 4;
inline constexpr uint32_t k_max_local_shadows      = 64;

enum class LightType : uint32_t
{
    Directional,
    Point,
    Spot,
    Rect
};

// Every light type. A point light keeps the default cone terms, which make its cone factor exactly 1. A rectangle
// keeps one world half edge in `direction` and the other in `angle_scale`, `angle_offset` and `edge_z`.
struct GPULightData
{
    Math::Vec3f position;
    float       radius       = 10.0f;
    Math::Vec3f color        = {1.0f, 1.0f, 1.0f};
    float       intensity    = 1.0f;
    Math::Vec3f direction    = {0.0f, -1.0f, 0.0f};
    int32_t     shadow_index = -1; // -1: none
    float       angle_scale  = 0.0f;
    float       angle_offset = 1.0f;
    float       edge_z       = 0.0f;
    LightType   type         = LightType::Point;
    float       volumetric   = 1.0f; // how much of it shows in fog
    float       spare[3]     = {};   // for cookies and light profiles
};
static_assert(sizeof(GPULightData) == 80);

// What a light's shadow needs beyond what shades it.
struct ShadowSource
{
    uint64_t key  = 0;    // the same light has the same key every frame
    float    size = 0.0f; // a local light's radius; the tangent of the sun's angular radius
};

struct GPUShadowView
{
    Math::Mat4f view_projection;
    Math::Vec4f atlas_rect; // offset and size in atlas uv
    Math::Vec4f params;     // x: texel size in world units (per unit distance when y is set)
    Math::Vec4f range;      // near, far, source size, the sun view's depth range
};
static_assert(sizeof(GPUShadowView) == 112);

} // namespace Ignis
