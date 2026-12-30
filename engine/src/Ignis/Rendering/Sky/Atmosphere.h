#pragma once

#include "Ignis/Math/Math.h"
#include "Ignis/Rendering/Core/PipelineEntry.h"
#include "Ignis/Rendering/RenderGraph/RGBuilder.h"
#include "Ignis/Rendering/Resources/Material.h"
#include "Ignis/Rendering/Sky/Environment.h"
#include "Ignis/Rendering/Sky/Fog.h"

#include <cstddef>

namespace Ignis
{

// The planet and the air of Hillaire 2020, in kilometres. Mirrored by shaders/sky/Atmosphere.hlsl.
inline constexpr float k_ground_radius = 6360.0f;
inline constexpr float k_top_radius    = 6460.0f;

struct alignas(16) AtmosphereParams
{
    Math::Vec3f rayleigh_scattering; // per km at sea level
    float       mie_scattering = 0.0f;
    Math::Vec3f ozone_absorption;
    float       mie_absorption = 0.0f;
    Math::Vec3f ground_albedo;
    float       mie_anisotropy = 0.0f;
    Math::Vec3f sun_direction{0.0f, 1.0f, 0.0f}; // towards the sun
    float       sun_angular_radius = 0.0f;
    Math::Vec3f sun_illuminance; // outside the atmosphere; zero without a sun
    float       camera_altitude = 0.0f;
};
static_assert(sizeof(AtmosphereParams) == 80);
static_assert(offsetof(AtmosphereParams, sun_direction) == 48);

struct AtmosphereSettings
{
    Math::Vec3f ground_albedo  = {0.3f, 0.3f, 0.3f};
    float       rayleigh_scale = 1.0f;
    float       mie_scale      = 1.0f;
    float       mie_anisotropy = 0.8f;
    float       ozone_scale    = 1.0f;
    float       sun_disc_angle = 0.545f; // degrees
};

AtmosphereParams make_atmosphere_params(const AtmosphereSettings& settings = {});

// What survives the path from an altitude out to space, along a direction with this cosine to the zenith. Zero when
// the planet is in the way.
Math::Vec3f transmittance_to_space(const AtmosphereParams& air, float altitude, float cos_zenith);

// What the sun's light keeps on its way to the ground, fading as the disc crosses the horizon.
Math::Vec3f sun_tint(const AtmosphereParams& air, const Math::Vec3f& toward_sun);

struct AtmospherePipelines
{
    SharedPtr<ComputePipelineEntry> transmittance;
    SharedPtr<ComputePipelineEntry> multiscatter;
    SharedPtr<ComputePipelineEntry> sky_view;
    SharedPtr<Material>             sky;
    SharedPtr<ComputePipelineEntry> capture;
    SharedPtr<ComputePipelineEntry> downsample;
    SharedPtr<ComputePipelineEntry> irradiance;
    SharedPtr<ComputePipelineEntry> prefilter;
    SharedPtr<ComputePipelineEntry> aerial;
};

// The columns and rows of the air volumes over the screen, and their slices along each ray.
inline constexpr uint32_t k_aerial_size = 32;
// Kilometres beyond which the last slice stands for the rest.
inline constexpr float k_aerial_max_range = 128.0f;

// Capture and mips, irradiance, then one prefilter mip each.
inline constexpr uint32_t k_sky_light_stages = 7;

// One view's tables, kept between its frames.
struct AtmosphereState
{
    GRITexture2DPtr transmittance;
    GRITexture2DPtr multiscatter;
    GRITexture2DPtr sky_view;
    uint64_t        table_key = 0;

    // The air between the camera and the scene, in columns over the screen and slices along each ray.
    GRITexture2DPtr aerial_scattering; // for a sun of one
    GRITexture2DPtr aerial_transmittance;
    float           aerial_range = 0.0f; // world metres the last slice reaches; zero when there is none

    // The sky light, built a stage a frame into the set that is not in use.
    EnvironmentMaps light[2];
    uint32_t        front       = 0;
    uint32_t        stage       = 0;
    uint64_t        light_key   = 0; // of the front set; zero when there is nothing to show yet
    uint64_t        pending_key = 0;

    const EnvironmentMaps& environment() const
    {
        return light[front];
    }
    // For a scene without an atmosphere: the next one starts from a whole new sky light.
    void invalidate_light()
    {
        light_key = 0;
        stage     = 0;
    }
};

struct AtmosphereHandles
{
    RGTextureHandle transmittance;
    RGTextureHandle multiscatter;
    RGTextureHandle sky_view;
    // The front set of the sky light.
    RGTextureHandle radiance;
    RGTextureHandle irradiance;
    RGTextureHandle prefilter;
    // Invalid without aerial perspective.
    RGTextureHandle aerial_scattering;
    RGTextureHandle aerial_transmittance;
};

// Records the passes for whatever the state has not computed for these parameters yet. The air volumes follow the
// camera, so they are made every time: `range` is the kilometres they reach, zero for none.
AtmosphereHandles add_atmosphere_passes(RGBuilder& builder, AtmosphereState& state,
                                        const AtmospherePipelines& pipelines, const AtmosphereParams& air,
                                        const SkyCamera& camera, float range);

// Draws the sky and the sun's disc behind the scene, into the current pass.
void draw_atmosphere_sky(GRICommandList& cmd, const AtmospherePipelines& pipelines, const AtmosphereParams& air,
                         const SkyCamera& camera, GRITexture2D* sky_view, GRITexture2D* transmittance,
                         GRITexture2D* irradiance, GRITexture2D* fog_volume, const GPUFog& fog);

} // namespace Ignis
