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

constexpr uint32_t k_radiance_size     = 128;
constexpr uint32_t k_radiance_mips     = 8;
constexpr uint32_t k_irradiance_size   = 32;
constexpr uint32_t k_prefilter_size    = 128;
constexpr uint32_t k_prefilter_mips    = 5; // Shading.hlsl reads up to mip 4
constexpr uint32_t k_prefilter_samples = 256;

SharedPtr<RenderTexture2D> make_cube(uint32_t size, uint32_t mips)
{
    GRITexture2DDesc desc;
    desc.width = desc.height    = size;
    desc.num_mip_levels         = mips;
    desc.format                 = GRIPixelFormat::RGBA16Float;
    desc.allow_unordered_access = true;
    return create_shared<RenderTexture2D>(RenderSystem::get_gri()->create_cubemap(desc), size, size, desc.format);
}

struct LightHandles
{
    RGTextureHandle radiance;
    RGTextureHandle irradiance;
    RGTextureHandle prefilter;
};

LightHandles import_light(RGBuilder& builder, const EnvironmentMaps& maps)
{
    return {builder.import_texture("sky_radiance", maps.radiance->get_texture()),
            builder.import_texture("sky_irradiance", maps.irradiance->get_texture()),
            builder.import_texture("sky_prefilter", maps.prefilter->get_texture())};
}

void bind_uniform(ShaderBinder& binder, const char* name, const void* data, uint32_t size)
{
    const auto uniforms = Renderer::get_frame_allocator().allocate(data, size);
    binder.uniform_buffer(name, uniforms.buffer, uniforms.offset);
}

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

GRITexture2DPtr make_volume()
{
    GRITexture2DDesc desc;
    desc.width = desc.height = desc.depth = k_aerial_size;
    desc.format                           = GRIPixelFormat::RGBA16Float;
    desc.allow_unordered_access           = true;
    return RenderSystem::get_gri()->create_texture2d(desc);
}

void add_aerial_pass(RGBuilder& builder, AtmosphereState& state, const AtmospherePipelines& pipelines,
                     const AtmosphereParams& air, const SkyCamera& camera, float range, AtmosphereHandles& handles)
{
    if (!state.aerial_scattering)
    {
        state.aerial_scattering    = make_volume();
        state.aerial_transmittance = make_volume();
    }
    handles.aerial_scattering    = builder.import_texture("aerial_scattering", state.aerial_scattering.get());
    handles.aerial_transmittance = builder.import_texture("aerial_transmittance", state.aerial_transmittance.get());

    struct View
    {
        Math::Vec4f forward, right, up, range;
    };
    const View view{camera.forward, camera.right, camera.up, {range, 0.0f, 0.0f, 0.0f}};

    builder.read_storage_texture(handles.transmittance);
    builder.read_storage_texture(handles.multiscatter);
    builder.write_storage_texture(handles.aerial_scattering);
    builder.write_storage_texture(handles.aerial_transmittance);
    builder.add_compute_pass(
        "AtmosphereAerial",
        [air, view, pipeline = pipelines.aerial, handles](const RGResources& resources, GRICommandList& cmd)
        {
            ShaderBinder binder(cmd, *pipeline);
            bind_params(binder, air);
            bind_uniform(binder, "g_aerial", &view, sizeof(view));
            binder.storage_texture("g_transmittance", resources.get(handles.transmittance));
            binder.storage_texture("g_multiscatter", resources.get(handles.multiscatter));
            binder.storage_texture("g_scattering", resources.get(handles.aerial_scattering));
            binder.storage_texture("g_kept", resources.get(handles.aerial_transmittance));
            cmd.dispatch(k_aerial_size / 8, k_aerial_size / 8, 1);
        });
}

void add_light_stage(RGBuilder& builder, uint32_t stage, const AtmospherePipelines& pipelines,
                     const AtmosphereParams& air, RGTextureHandle sky_view, const LightHandles& light)
{
    if (stage == 0)
    {
        builder.read_storage_texture(sky_view);
        builder.write_storage_texture(light.radiance);
        builder.add_compute_pass("SkyLightCapture",
                                 [air, capture = pipelines.capture, downsample = pipelines.downsample, sky_view,
                                  radiance = light.radiance](const RGResources& resources, GRICommandList& cmd)
                                 {
                                     ShaderBinder binder(cmd, *capture);
                                     bind_params(binder, air);
                                     binder.storage_texture("g_sky_view", resources.get(sky_view));
                                     for (uint32_t face = 0; face < 6; ++face)
                                     {
                                         const uint32_t params[4] = {face, k_radiance_size, 0, 0};
                                         bind_uniform(binder, "g_params", params, sizeof(params));
                                         binder.storage_texture("g_output", resources.get(radiance), 0, face);
                                         cmd.dispatch(k_radiance_size / 8, k_radiance_size / 8, 1);
                                     }

                                     ShaderBinder mips(cmd, *downsample);
                                     for (uint32_t mip = 1; mip < k_radiance_mips; ++mip)
                                     {
                                         const uint32_t groups = ((k_radiance_size >> mip) + 7) / 8;
                                         for (uint32_t face = 0; face < 6; ++face)
                                         {
                                             mips.storage_texture("g_source", resources.get(radiance), mip - 1, face);
                                             mips.storage_texture("g_output", resources.get(radiance), mip, face);
                                             cmd.dispatch(groups, groups, 1);
                                         }
                                     }
                                 });
        return;
    }

    builder.read_storage_texture(light.radiance);
    if (stage == 1)
    {
        builder.write_storage_texture(light.irradiance);
        builder.add_compute_pass("SkyLightIrradiance",
                                 [pipeline = pipelines.irradiance, radiance = light.radiance,
                                  irradiance = light.irradiance](const RGResources& resources, GRICommandList& cmd)
                                 {
                                     ShaderBinder binder(cmd, *pipeline);
                                     binder.storage_texture("g_env_cube", resources.get(radiance), 0,
                                                            k_all_array_slices);
                                     for (uint32_t face = 0; face < 6; ++face)
                                     {
                                         const uint32_t params[4] = {face, k_irradiance_size, 0, 0};
                                         bind_uniform(binder, "g_params", params, sizeof(params));
                                         binder.storage_texture("g_output", resources.get(irradiance), 0, face);
                                         cmd.dispatch(k_irradiance_size / 8, k_irradiance_size / 8, 1);
                                     }
                                 });
        return;
    }

    const uint32_t mip = stage - 2;
    builder.write_storage_texture(light.prefilter);
    builder.add_compute_pass("SkyLightPrefilter",
                             [mip, pipeline = pipelines.prefilter, radiance = light.radiance,
                              prefilter = light.prefilter](const RGResources& resources, GRICommandList& cmd)
                             {
                                 ShaderBinder binder(cmd, *pipeline);
                                 binder.storage_texture("g_env_cube", resources.get(radiance), 0, k_all_array_slices);
                                 const uint32_t size = k_prefilter_size >> mip;
                                 const float    roughness =
                                     static_cast<float>(mip) / static_cast<float>(k_prefilter_mips - 1);
                                 for (uint32_t face = 0; face < 6; ++face)
                                 {
                                     const struct
                                     {
                                         uint32_t face_index, mip_size;
                                         float    roughness;
                                         uint32_t num_samples, env_res, pad[3];
                                     } params = {face, size, roughness, k_prefilter_samples, k_radiance_size, {}};
                                     bind_uniform(binder, "g_params", &params, sizeof(params));
                                     binder.storage_texture("g_output", resources.get(prefilter), mip, face);
                                     cmd.dispatch((size + 7) / 8, (size + 7) / 8, 1);
                                 }
                             });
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
                                        const AtmospherePipelines& pipelines, const AtmosphereParams& air,
                                        const SkyCamera& camera, float range)
{
    if (!pipelines.transmittance || !pipelines.multiscatter || !pipelines.sky_view || !pipelines.capture ||
        !pipelines.downsample || !pipelines.irradiance || !pipelines.prefilter || !pipelines.aerial)
    {
        return {};
    }
    if (!state.transmittance)
    {
        state.transmittance = make_table(256, 64);
        state.multiscatter  = make_table(32, 32);
        state.sky_view      = make_table(192, 108);
        for (EnvironmentMaps& maps : state.light)
        {
            maps = {make_cube(k_radiance_size, k_radiance_mips), make_cube(k_irradiance_size, 1),
                    make_cube(k_prefilter_size, k_prefilter_mips)};
        }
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
    if (range > 0.0f)
    {
        add_aerial_pass(builder, state, pipelines, air, camera, range, handles);
    }

    // The camera's altitude is left out, so flying does not rebuild the light.
    const uint64_t light_key = hash_of(&air.sun_direction, sizeof(air.sun_direction),
                                       hash_of(&air.sun_illuminance, sizeof(air.sun_illuminance), table_key));
    // Each set is imported once: the graph orders passes by handle, not by the texture behind it.
    LightHandles front;
    if (state.light_key == 0)
    {
        front = import_light(builder, state.environment());
        for (uint32_t stage = 0; stage < k_sky_light_stages; ++stage)
        {
            add_light_stage(builder, stage, pipelines, air, handles.sky_view, front);
        }
        state.light_key = light_key;
        state.stage     = 0;
    }
    else
    {
        LightHandles back;
        bool         swapped = false;
        if (state.stage > 0 || light_key != state.light_key)
        {
            if (state.stage == 0)
            {
                state.pending_key = light_key;
            }
            back = import_light(builder, state.light[1 - state.front]);
            add_light_stage(builder, state.stage, pipelines, air, handles.sky_view, back);
            if (++state.stage == k_sky_light_stages)
            {
                state.stage     = 0;
                state.front     = 1 - state.front;
                state.light_key = state.pending_key;
                swapped         = true;
            }
        }
        front = swapped ? back : import_light(builder, state.environment());
    }

    handles.radiance   = front.radiance;
    handles.irradiance = front.irradiance;
    handles.prefilter  = front.prefilter;
    return handles;
}

void draw_atmosphere_sky(GRICommandList& cmd, const AtmospherePipelines& pipelines, const AtmosphereParams& air,
                         const SkyCamera& camera, GRITexture2D* sky_view, GRITexture2D* transmittance,
                         GRITexture2D* irradiance, const GPUFog& fog)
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
    const auto haze = Renderer::get_frame_allocator().allocate(&fog, sizeof(fog));
    binder.uniform_buffer("g_fog", haze.buffer, haze.offset);
    binder.texture("g_irradiance", irradiance);
    cmd.draw_primitives(3);
}

} // namespace Ignis
