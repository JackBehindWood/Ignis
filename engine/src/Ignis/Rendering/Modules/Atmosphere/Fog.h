#pragma once

#include "Ignis/Math/Math.h"
#include "Ignis/Settings/EngineSettings.h"

#include <algorithm>

namespace Ignis
{

// Screen pixels a side of a froxel, and froxels along a ray.
struct FogGrid
{
    uint32_t tile;
    uint32_t slices;
};

inline FogGrid fog_grid(VolumetricQuality quality)
{
    constexpr FogGrid k_grids[] = {{24, 48}, {16, 64}, {12, 96}};
    return k_grids[static_cast<uint8_t>(quality)];
}

// What a scene says about its fog.
struct FogSettings
{
    float       density             = 0.0f; // per metre at the base height
    float       height_falloff      = 0.0f;
    float       base_height         = 0.0f;
    Math::Vec3f albedo              = {1.0f, 1.0f, 1.0f};
    float       anisotropy          = 0.0f;
    float       start_distance      = 0.0f;
    float       volumetric_distance = 64.0f;
    float       ambient_scale       = 1.0f;
};

// As the shaders read it (Fog in Fog.hlsl). All zero is no fog.
struct alignas(16) GPUFog
{
    Math::Vec4f albedo_density;        // w: the density at the camera's height
    Math::Vec4f sun_direction_falloff; // towards the sun
    Math::Vec4f sun_light_start;       // pre-exposed
    Math::Vec4f ambient_anisotropy;    // the sky's maps to the light the fog gets from them
    Math::Vec4f volume;                // x: view depth the froxels reach, zero without; yz: screen uv to theirs
};

inline GPUFog make_fog(const FogSettings& fog, float camera_height, const Math::Vec3f& toward_sun,
                       const Math::Vec3f& sun_light, const Math::Vec3f& sky_scale)
{
    const float       above   = Math::clamp(-fog.height_falloff * (camera_height - fog.base_height), -80.0f, 80.0f);
    const float       density = Math::max(fog.density, 0.0f) * Math::exp(above);
    const Math::Vec3f ambient = sky_scale * Math::max(fog.ambient_scale, 0.0f);
    return {{fog.albedo.x, fog.albedo.y, fog.albedo.z, density},
            {toward_sun.x, toward_sun.y, toward_sun.z, Math::max(fog.height_falloff, 0.0f)},
            {sun_light.x, sun_light.y, sun_light.z, Math::max(fog.start_distance, 0.0f)},
            {ambient.x, ambient.y, ambient.z, Math::clamp(fog.anisotropy, -0.9f, 0.9f)},
            {}};
}

// As the shaders read it (Air in Air.hlsl). All zero is clear air.
struct alignas(16) AirConstants
{
    GPUFog fog;
    float  aerial_inverse_range = 0.0f; // one over the metres the air volumes reach
};
static_assert(sizeof(AirConstants) == 96);

} // namespace Ignis
