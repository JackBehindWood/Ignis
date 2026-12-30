#include "igpch.h"
#include "FogPass.h"
#include "Ignis/Rendering/Core/Renderer.h"
#include "Ignis/Rendering/Core/ShaderBinder.h"
#include "Ignis/Rendering/Passes/PassCommon.h"
#include "Ignis/Rendering/RenderGraph/RGBuilder.h"

namespace Ignis
{

RGTextureHandle add_fog_passes(SceneView& view, const RenderScene& rs, RGBuilder& builder,
                               const LightingHandles& lighting)
{
    const FogPipelines pipelines = Renderer::get_global_cache().get_fog_pipelines();
    if (!pipelines.inject || !pipelines.integrate)
    {
        return {};
    }
    const ViewState&      state = view.state();
    const RGTextureDesc   desc{(state.width + k_fog_tile - 1) / k_fog_tile,
                               (state.height + k_fog_tile - 1) / k_fog_tile,
                               GRIPixelFormat::RGBA16Float,
                               1,
                               1,
                               true,
                               k_fog_slices};
    const RGTextureHandle media  = builder.create_texture("fog_media", desc);
    const RGTextureHandle summed = builder.create_texture("fog_summed", desc);

    const SkyCamera camera = SkyCamera::from_matrices(rs.camera.view, rs.camera.projection);
    struct View
    {
        Math::Vec4f forward, right, up;
    };
    const View froxels{camera.forward, camera.right, camera.up};

    read_lighting(builder, lighting);
    builder.write_storage_texture(media);
    builder.add_compute_pass(
        "FogInject",
        [&view, lighting, froxels, media, desc, pipeline = pipelines.inject,
         environment = scene_environment(view, rs, lighting)](const RGResources& resources, GRICommandList& cmd)
        {
            ShaderBinder binder(cmd, *pipeline);
            bind_lighting(binder, view, resources, lighting, environment);
            bind_uniform(binder, "g_fog_view", &froxels, sizeof(froxels));
            binder.storage_texture("g_media", resources.get(media));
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
