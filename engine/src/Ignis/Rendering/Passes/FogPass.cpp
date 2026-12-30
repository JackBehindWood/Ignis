#include "igpch.h"
#include "FogPass.h"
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

RGTextureHandle add_fog_passes(SceneView& view, const RenderScene& rs, RGBuilder& builder,
                               const LightingHandles& lighting)
{
    const FogPipelines pipelines = Renderer::get_global_cache().get_fog_pipelines();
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
        const RGHistoryTextureHandles history = builder.import_history("fog_media", state.fog_history, desc);
        media                                 = history.current;
        // Slices lie by the distance reached, so froxels of another distance are elsewhere.
        if (history.previous_valid && state.fog_history_reach == state.fog.volume.x)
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
        froxels.history      = {k_history, state.pre_exposure / state.fog_history_pre_exposure, 0.0f, 0.0f};
    }
    state.fog_history_pre_exposure = state.pre_exposure;
    state.fog_history_reach        = state.fog.volume.x;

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
                             [&view, froxels, media, summed, desc,
                              pipeline = pipelines.integrate](const RGResources& resources, GRICommandList& cmd)
                             {
                                 ShaderBinder binder(cmd, *pipeline);
                                 bind_view_frame(view.state(), binder);
                                 bind_uniform(binder, "g_fog_view", &froxels, sizeof(froxels));
                                 binder.storage_texture("g_media", resources.get(media));
                                 binder.storage_texture("g_summed", resources.get(summed));
                                 cmd.dispatch((desc.width + 7) / 8, (desc.height + 7) / 8, 1);
                             });
    return summed;
}

} // namespace Ignis
