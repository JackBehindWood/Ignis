#pragma once

#include "Ignis/Math/Math.h"

#include <algorithm>
#include <cmath>

namespace Ignis
{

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
};

inline GPUFog make_fog(const FogSettings& fog, float camera_height, const Math::Vec3f& toward_sun,
                       const Math::Vec3f& sun_light, const Math::Vec3f& sky_scale)
{
    const float       above   = std::clamp(-fog.height_falloff * (camera_height - fog.base_height), -80.0f, 80.0f);
    const float       density = std::max(fog.density, 0.0f) * std::exp(above);
    const Math::Vec3f ambient = sky_scale * std::max(fog.ambient_scale, 0.0f);
    return {{fog.albedo.x, fog.albedo.y, fog.albedo.z, density},
            {toward_sun.x, toward_sun.y, toward_sun.z, std::max(fog.height_falloff, 0.0f)},
            {sun_light.x, sun_light.y, sun_light.z, std::max(fog.start_distance, 0.0f)},
            {ambient.x, ambient.y, ambient.z, std::clamp(fog.anisotropy, -0.9f, 0.9f)}};
}

} // namespace Ignis
