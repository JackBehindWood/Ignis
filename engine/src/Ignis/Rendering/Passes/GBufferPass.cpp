#include "igpch.h"
#include "GBufferPass.h"
#include "Ignis/Rendering/Core/Renderer.h"
#include "Ignis/Rendering/Core/ShaderBinder.h"
#include "Ignis/Rendering/RenderGraph/RGBuilder.h"

namespace Ignis
{

GBufferHandles add_gbuffer_pass(SceneView& view, RGBuilder& builder, RGTextureHandle color, RGTextureHandle depth,
                                const DrawHandles& draws, const RGBindingSet& media, RGTextureHandle fog)
{
    ViewState&               state  = view.state();
    const RenderTargetLayout layout = Renderer::get_gbuffer_layout();
    const auto               target = [&](const char* name, uint32_t slot)
    {
        RGTextureDesc desc;
        desc.width  = state.width;
        desc.height = state.height;
        desc.format = layout.colors[slot];
        return builder.create_texture(name, desc);
    };
    // Screen space effects read the normals outside this graph's transients, as the forward path writes them.
    const RGTextureHandle normal = state.needs.surfaces
                                       ? builder.import_texture("gbuffer_normal", state.screen_normal_rt.get())
                                       : target("gbuffer_normal", 2);
    const GBufferHandles  gbuffer{target("gbuffer_albedo", 1), normal, target("gbuffer_occlusion", 3)};

    read_draws(builder, draws);
    builder.read(media);
    if (fog.is_valid())
    {
        builder.read_texture(fog);
    }
    builder.write_render_target(0, color, RGColorAttachmentDesc::clear({0.0f, 0.0f, 0.0f, 1.0f}));
    builder.write_render_target(1, gbuffer.albedo_metallic, RGColorAttachmentDesc::clear({0.0f, 0.0f, 0.0f, 0.0f}));
    builder.write_render_target(2, gbuffer.normal_roughness, RGColorAttachmentDesc::clear({0.0f, 0.0f, 0.0f, 1.0f}));
    builder.write_render_target(3, gbuffer.occlusion, RGColorAttachmentDesc::clear({0.0f, 0.0f, 0.0f, 0.0f}));
    builder.write_depth_stencil(depth, {GRILoadAction::Clear, GRIStoreAction::Store, k_far_depth});
    builder.add_pass("GBuffer", RGPassType::Graphics,
                     [&view, &state, media, fog](const RGResources& resources, GRICommandList& cmd)
                     {
                         if (state.fwd_batches.empty() || !state.frame_buffers().entity_data ||
                             !state.frame_buffers().visible_indices || !bind_scene_geometry(cmd))
                         {
                             return;
                         }
                         const uint32_t         depth_count = static_cast<uint32_t>(state.depth_batches.size());
                         const PipelineEntry*   current     = nullptr;
                         Optional<ShaderBinder> binder;
                         for (uint32_t i = 0; i < static_cast<uint32_t>(state.fwd_batches.size()); ++i)
                         {
                             const DrawBatch&     batch    = state.fwd_batches[i];
                             const PipelineEntry* pipeline = batch.material->get_gbuffer_entry();
                             if (!pipeline)
                             {
                                 continue;
                             }
                             if (pipeline != current)
                             {
                                 current = pipeline;
                                 binder.emplace(cmd, *current);
                                 bind_view_frame(state, *binder);
                                 bind_instances(state, *binder);
                                 // Emissive is dimmed by the air here, as the lighting pass cannot reach it.
                                 binder->texture("g_aerial_transmittance", Renderer::get_black_volume());
                                 for (const RGBinding& binding : media)
                                 {
                                     if (GRITexture2D* texture = resources.try_get(binding.texture))
                                     {
                                         binder->texture(binding.name, texture);
                                     }
                                 }
                                 GRITexture2D* froxels = resources.try_get(fog);
                                 binder->texture("g_fog_volume", froxels ? froxels : Renderer::get_black_volume());
                             }
                             cmd.set_front_face(batch.mirrored);
                             binder->uniform_buffer("g_material", batch.material->get_params_buffer()
                                                                      ? batch.material->get_params_buffer()
                                                                      : Renderer::get_default_material_params());
                             cmd.draw_indexed_primitives_indirect(
                                 state.frame_buffers().draw_args.get(),
                                 (depth_count + i) * static_cast<uint32_t>(sizeof(DrawIndexedArguments)));
                         }
                     });
    return gbuffer;
}

} // namespace Ignis
