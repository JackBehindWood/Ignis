#include "igpch.h"
#include "ForwardPipeline.h"
#include "Ignis/Rendering/Core/Renderer.h"
#include "Ignis/Rendering/Core/ShaderBinder.h"
#include "Ignis/Rendering/Lighting/LightBuffers.h"
#include "Ignis/Rendering/Passes/DepthPrePass.h"
#include "Ignis/Rendering/RenderGraph/RGBuilder.h"

namespace Ignis
{

void ForwardPipeline::add_passes(SceneView& view, const RenderScene& rs, RGBuilder& builder,
                                 const PipelineInputs& inputs)
{
    ViewState& state                                                             = view.state();
    const auto [color, depth, draws, gpu_visible, atlases, atmosphere, clusters] = inputs;

    add_depth_prepass(view, builder, depth, draws, gpu_visible);

    builder.read_texture(depth);
    for (const RGTextureHandle atlas : {atlases.cascades, atlases.local})
    {
        if (atlas.is_valid())
        {
            builder.read_texture(atlas);
        }
    }

    for (const RGTextureHandle table : {atmosphere.sky_view, atmosphere.transmittance, atmosphere.radiance,
                                        atmosphere.irradiance, atmosphere.prefilter})
    {
        if (table.is_valid())
        {
            builder.read_texture(table);
        }
    }

    // --- Forward scene pass ---
    read_draws(builder, draws);
    if (clusters.is_valid())
    {
        builder.read_storage_buffer(clusters);
    }
    builder.write_render_target(0, color, RGColorAttachmentDesc::clear({0.0f, 0.0f, 0.0f, 1.0f}));
    builder.write_depth_stencil(depth, {GRILoadAction::Load, GRIStoreAction::Store, k_far_depth});
    const bool            draw_sky    = rs.has_sky && view.debug_mode == 0;
    const EnvironmentMaps environment = atmosphere.radiance.is_valid() ? state.atmosphere.environment()
                                        : rs.has_sky ? Renderer::get_global_cache().get_scene_environment()
                                                     : EnvironmentMaps{};
    builder.add_pass(
        "ForwardScene", RGPassType::Graphics,
        [&view, &state, draw_sky, environment, sky_camera = rs.sky_camera, cascades = atlases.cascades,
         local = atlases.local, atmosphere, air = rs.atmosphere,
         clusters](const RGResources& resources, GRICommandList& cmd)
        {
            if (draw_sky && air && atmosphere.sky_view.is_valid())
            {
                draw_atmosphere_sky(cmd, Renderer::get_global_cache().get_atmosphere_pipelines(), *air, sky_camera,
                                    resources.get(atmosphere.sky_view), resources.get(atmosphere.transmittance));
            }
            else if (draw_sky)
            {
                Renderer::draw_sky(cmd, Renderer::get_frame_allocator(), environment, sky_camera, false);
            }
            if (state.fwd_batches.empty() || !state.frame_buffers().entity_data ||
                !state.frame_buffers().visible_indices)
            {
                return;
            }
            if (!bind_scene_geometry(cmd))
            {
                return;
            }
            const uint32_t         depth_count = static_cast<uint32_t>(state.depth_batches.size());
            const PipelineEntry*   current     = nullptr;
            const Material*        current_mat = nullptr;
            Optional<ShaderBinder> binder;
            for (uint32_t i = 0; i < static_cast<uint32_t>(state.fwd_batches.size()); ++i)
            {
                const DrawBatch& batch = state.fwd_batches[i];
                if (batch.pipeline != current)
                {
                    current     = batch.pipeline;
                    current_mat = nullptr;
                    binder.emplace(cmd, *current);
                    view.bind_frame(*binder);
                    Renderer::bind_ibl(*binder, environment);
                    bind_lights(*binder, state.lights, clusters.is_valid() ? resources.get(clusters) : nullptr);
                    if (GRITexture2D* atlas = resources.try_get(cascades))
                    {
                        binder->texture("g_shadow_cascades", atlas);
                    }
                    if (GRITexture2D* atlas = resources.try_get(local))
                    {
                        binder->texture("g_shadow_local", atlas);
                    }
                    bind_instances(state, *binder);
                }
                cmd.set_front_face(batch.mirrored);
                if (batch.material != current_mat)
                {
                    GRIBuffer* params = batch.material->get_params_buffer() ? batch.material->get_params_buffer()
                                                                            : Renderer::get_default_material_params();
                    binder->uniform_buffer("g_material", params);
                    current_mat = batch.material;
                }
                cmd.draw_indexed_primitives_indirect(state.frame_buffers().draw_args.get(),
                                                     (depth_count + i) *
                                                         static_cast<uint32_t>(sizeof(DrawIndexedArguments)));
            }
        });
}

} // namespace Ignis
