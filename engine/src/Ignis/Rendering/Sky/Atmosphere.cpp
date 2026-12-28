#include "igpch.h"
#include "Atmosphere.h"
#include "Ignis/Rendering/Core/Renderer.h"
#include "Ignis/Rendering/Core/RenderSystem.h"
#include "Ignis/Rendering/Core/ShaderBinder.h"
#include "Ignis/Rendering/GRI/GRI.h"
#include "Ignis/Rendering/Shaders/ShaderCache.h"

namespace Ignis
{

namespace
{

GRITexture2DPtr make_table(uint32_t width, uint32_t height)
{
    GRITexture2DDesc desc;
    desc.width                  = width;
    desc.height                 = height;
    desc.format                 = GRIPixelFormat::RGBA16Float;
    desc.allow_unordered_access = true;
    return RenderSystem::get_gri()->create_texture2d(desc);
}

uint64_t hash_of(const void* data, size_t size, uint64_t seed)
{
    return RuntimePathId::fnv1a({static_cast<const char*>(data), size}) ^ (seed * 1099511628211ull);
}

void bind_params(ShaderBinder& binder, const AtmosphereParams& air)
{
    const auto uniforms = Renderer::get_frame_allocator().allocate(&air, sizeof(air));
    binder.uniform_buffer("g_air", uniforms.buffer, uniforms.offset);
}

} // namespace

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
    const float length = -b + std::sqrt(std::max(0.0f, b * b - r * r + k_top_radius * k_top_radius));
    const float step   = length / k_steps;

    float rayleigh = 0.0f, mie = 0.0f, ozone = 0.0f;
    for (int i = 0; i < k_steps; ++i)
    {
        const float t = (static_cast<float>(i) + 0.5f) * step;
        const float h = std::sqrt(r * r + t * t + 2.0f * b * t) - k_ground_radius;
        rayleigh += std::exp(-h / 8.0f) * step;
        mie += std::exp(-h / 1.2f) * step;
        ozone += std::max(0.0f, 1.0f - std::abs(h - 25.0f) / 15.0f) * step;
    }
    const float       haze  = (air.mie_scattering + air.mie_absorption) * mie;
    const Math::Vec3f depth = air.rayleigh_scattering * rayleigh + air.ozone_absorption * ozone;
    return {std::exp(-depth.x - haze), std::exp(-depth.y - haze), std::exp(-depth.z - haze)};
}

Math::Vec3f sun_tint(const AtmosphereParams& air, const Math::Vec3f& toward_sun)
{
    const float size    = std::max(std::sin(air.sun_angular_radius), 1e-4f);
    const float t       = Math::clamp((toward_sun.y + size) / (2.0f * size), 0.0f, 1.0f);
    const float visible = t * t * (3.0f - 2.0f * t);
    if (visible <= 0.0f)
    {
        return Math::Vec3f::zero();
    }
    return transmittance_to_space(air, 0.0f, std::max(toward_sun.y, 0.0f)) * visible;
}

AtmosphereHandles add_atmosphere_passes(RGBuilder& builder, AtmosphereState& state,
                                        const AtmospherePipelines& pipelines, const AtmosphereParams& air)
{
    if (!pipelines.transmittance || !pipelines.multiscatter || !pipelines.sky_view)
    {
        return {};
    }
    if (!state.transmittance)
    {
        state.transmittance = make_table(256, 64);
        state.multiscatter  = make_table(32, 32);
        state.sky_view      = make_table(192, 108);
    }

    AtmosphereHandles handles;
    handles.transmittance = builder.import_texture("atmosphere_transmittance", state.transmittance.get());
    handles.multiscatter  = builder.import_texture("atmosphere_multiscatter", state.multiscatter.get());

    // The tables depend on the air alone, and on the shaders that fill them.
    const uint64_t table_key =
        hash_of(&air, offsetof(AtmosphereParams, sun_direction), ShaderCache::get().generation() + 1);
    if (table_key != state.table_key)
    {
        state.table_key = table_key;

        builder.write_storage_texture(handles.transmittance);
        builder.add_compute_pass("AtmosphereTransmittance",
                                 [air, pipeline = pipelines.transmittance,
                                  output = handles.transmittance](const RGResources& resources, GRICommandList& cmd)
                                 {
                                     ShaderBinder binder(cmd, *pipeline);
                                     bind_params(binder, air);
                                     binder.storage_texture("g_output", resources.get(output));
                                     cmd.dispatch(256 / 8, 64 / 8, 1);
                                 });

        builder.read_storage_texture(handles.transmittance);
        builder.write_storage_texture(handles.multiscatter);
        builder.add_compute_pass("AtmosphereMultiscatter",
                                 [air, pipeline = pipelines.multiscatter, input = handles.transmittance,
                                  output = handles.multiscatter](const RGResources& resources, GRICommandList& cmd)
                                 {
                                     ShaderBinder binder(cmd, *pipeline);
                                     bind_params(binder, air);
                                     binder.storage_texture("g_transmittance", resources.get(input));
                                     binder.storage_texture("g_output", resources.get(output));
                                     cmd.dispatch(32 / 8, 32 / 8, 1);
                                 });
    }

    handles.sky_view = builder.import_texture("atmosphere_sky_view", state.sky_view.get());
    builder.read_storage_texture(handles.transmittance);
    builder.read_storage_texture(handles.multiscatter);
    builder.write_storage_texture(handles.sky_view);
    builder.add_compute_pass(
        "AtmosphereSkyView",
        [air, pipeline = pipelines.sky_view, handles](const RGResources& resources, GRICommandList& cmd)
        {
            ShaderBinder binder(cmd, *pipeline);
            bind_params(binder, air);
            binder.storage_texture("g_transmittance", resources.get(handles.transmittance));
            binder.storage_texture("g_multiscatter", resources.get(handles.multiscatter));
            binder.storage_texture("g_output", resources.get(handles.sky_view));
            cmd.dispatch(192 / 8, (108 + 7) / 8, 1);
        });
    return handles;
}

void draw_atmosphere_sky(GRICommandList& cmd, const AtmospherePipelines& pipelines, const AtmosphereParams& air,
                         const SkyCamera& camera, GRITexture2D* sky_view, GRITexture2D* transmittance)
{
    if (!pipelines.sky)
    {
        return;
    }
    const auto view = Renderer::get_frame_allocator().allocate(&camera, sizeof(camera));

    ShaderBinder binder(cmd, *pipelines.sky->get_pipeline_entry());
    binder.uniform_buffer("g_camera", view.buffer, view.offset);
    bind_params(binder, air);
    binder.texture("g_sky_view", sky_view);
    binder.texture("g_transmittance", transmittance);
    cmd.draw_primitives(3);
}

} // namespace Ignis
