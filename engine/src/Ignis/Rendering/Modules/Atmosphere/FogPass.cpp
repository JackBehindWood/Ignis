#include "igpch.h"
#include "FogPass.h"
#include "Ignis/Rendering/Modules/Atmosphere/SkySettings.h"
#include "Ignis/Rendering/Resources/Material.h"
#include "Ignis/Rendering/Core/Renderer.h"
#include "Ignis/Rendering/Core/ShaderBinder.h"
#include "Ignis/Rendering/Passes/PassCommon.h"
#include "Ignis/Rendering/Pipeline/Jitter.h"
#include "Ignis/Rendering/RenderGraph/RGBuilder.h"

namespace Ignis
{

namespace
{

// How much of last frame's froxels stays.
constexpr float k_history = 0.9f;

// As FogView in the fog shaders.
struct FroxelView
{
    Math::Vec4f forward;
    Math::Vec4f right;
    Math::Vec4f up;
    Math::Mat4f previous_view_projection;
    Math::Vec4f jitter  = {0.5f, 0.5f, 0.5f, 0.0f}; // where in its froxel each sample lies
    Math::Vec4f history = {};                       // x: how much of it, none without one; y: exposure change
};

} // namespace

GPUFog fog_constants(const RenderScene& rs, const ViewState& state, VolumetricQuality quality)
{
    const Optional<FogSettings>& settings = rs.settings.get<SkySettings>().fog;
    if (!settings || settings->density <= 0.0f || rs.camera.projection.m[15] != 0.0f)
    {
        return {};
    }
    Math::Vec3f toward_sun = Math::Vec3f::zero();
    Math::Vec3f sun_light  = Math::Vec3f::zero();
    if (!rs.lights.empty() && rs.lights.front().type == LightType::Directional)
    {
        const GPULightData& sun = rs.lights.front();
        toward_sun              = -sun.direction;
        sun_light               = sun.color * (sun.intensity * sun.volumetric * state.pre_exposure);
    }
    GPUFog         fog    = make_fog(*settings, rs.camera.position.y, toward_sun, sun_light, state.sky_scale);
    const uint32_t tile   = fog_grid(quality).tile;
    const auto     extent = [tile](uint32_t pixels)
    { return static_cast<float>(pixels) / static_cast<float>((pixels + tile - 1) / tile * tile); };
    fog.volume = {Math::max(settings->volumetric_distance, 1.0f), extent(state.width), extent(state.height), 0.0f};
    return fog;
}

RGTextureHandle add_fog_passes(SceneView& view, const RenderScene& rs, RGBuilder& builder,
                               const LightingHandles& lighting, const FogPipelines& pipelines, FogState& fog)
{
    if (!pipelines.inject || !pipelines.integrate)
    {
        return {};
    }
    ViewState&            state = view.state();
    const FogGrid         grid  = fog_grid(view.volumetric_quality);
    const RGTextureDesc   desc{(state.width + grid.tile - 1) / grid.tile,
                               (state.height + grid.tile - 1) / grid.tile,
                               GRIPixelFormat::RGBA16Float,
                               1,
                               1,
                               true,
                               grid.slices};
    const RGTextureHandle summed = builder.create_texture("fog_summed", desc);

    // A view that accumulates keeps its froxels, to blend the next frame's into.
    RGTextureHandle media;
    RGTextureHandle previous;
    if (state.temporal)
    {
        const RGHistoryTextureHandles history = builder.import_history("fog_media", fog.history, desc);
        media                                 = history.current;
        // Slices lie by the distance reached, so froxels of another distance are elsewhere.
        if (history.previous_valid && fog.history_reach == fog.air.fog.volume.x)
        {
            previous = history.previous;
        }
    }
    else
    {
        media = builder.create_texture("fog_media", desc);
    }

    const SkyCamera camera = SkyCamera::from_matrices(rs.camera.view, rs.camera.projection);
    FroxelView      froxels{camera.forward, camera.right, camera.up, state.previous_view_projection};
    if (previous.is_valid())
    {
        const uint32_t index = state.jitter_frame % k_jitter_samples + 1;
        froxels.jitter       = {halton(index, 2), halton(index, 3), halton(index, 5), 0.0f};
        froxels.history      = {k_history, state.pre_exposure / fog.history_pre_exposure, 0.0f, 0.0f};
    }
    fog.history_pre_exposure = state.pre_exposure;
    fog.history_reach        = fog.air.fog.volume.x;

    read_lighting(builder, lighting);
    if (previous.is_valid())
    {
        builder.read_texture(previous);
    }
    builder.write_storage_texture(media);
    builder.add_compute_pass(
        "FogInject",
        [&view, lighting, froxels, media, previous, desc, pipeline = pipelines.inject,
         environment = scene_environment(view, rs, lighting)](const RGResources& resources, GRICommandList& cmd)
        {
            ShaderBinder binder(cmd, *pipeline);
            bind_lighting(binder, view, resources, lighting, environment);
            bind_uniform(binder, "g_fog_view", &froxels, sizeof(froxels));
            binder.storage_texture("g_media", resources.get(media));
            GRITexture2D* last = resources.try_get(previous);
            binder.texture("g_previous", last ? last : Renderer::get_black_volume());
            cmd.dispatch((desc.width + 7) / 8, (desc.height + 7) / 8, 1);
        });
    builder.read_storage_texture(media);
    builder.write_storage_texture(summed);
    builder.add_compute_pass("FogIntegrate",
                             [&view, air = fog.air, froxels, media, summed, desc,
                              pipeline = pipelines.integrate](const RGResources& resources, GRICommandList& cmd)
                             {
                                 ShaderBinder binder(cmd, *pipeline);
                                 bind_view_frame(view.state(), binder);
                                 bind_uniform(binder, "g_air", &air, sizeof(air));
                                 bind_uniform(binder, "g_fog_view", &froxels, sizeof(froxels));
                                 binder.storage_texture("g_media", resources.get(media));
                                 binder.storage_texture("g_summed", resources.get(summed));
                                 cmd.dispatch((desc.width + 7) / 8, (desc.height + 7) / 8, 1);
                             });
    return summed;
}

void draw_fogged_sky(GRICommandList& cmd, const FogPipelines& pipelines, const SkyDraw& sky, const GPUFog& fog,
                     GRITexture2D* froxels)
{
    if (!pipelines.sky || !sky.environment)
    {
        return;
    }
    ShaderBinder binder(cmd, *pipelines.sky->get_pipeline_entry());
    bind_uniform(binder, "g_camera", &sky.camera, sizeof(sky.camera));
    bind_uniform(binder, "g_fog", &fog, sizeof(fog));
    binder.texture("g_sky", sky.environment.radiance->get_texture());
    binder.texture("g_irradiance", sky.environment.irradiance->get_texture());
    binder.texture("g_fog_volume", froxels ? froxels : Renderer::get_black_volume());
    cmd.draw_primitives(3);
}

} // namespace Ignis
