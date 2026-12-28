#include "igpch.h"
#include "ShadowPass.h"
#include "Ignis/Rendering/Core/ShaderBinder.h"
#include "Ignis/Rendering/RenderGraph/RGBuilder.h"

namespace Ignis
{
namespace
{

void add_atlas_pass(ViewState& state, RGBuilder& builder, RGTextureHandle atlas, bool cascade, const DrawHandles& draws)
{
    read_draws(builder, draws);
    builder.write_depth_stencil(atlas, {GRILoadAction::Clear, GRIStoreAction::Store, 1.0f});
    builder.add_pass(cascade ? "ShadowCascades" : "ShadowLocal", RGPassType::Graphics,
                     [&state, cascade](const RGResources&, GRICommandList& cmd)
                     {
                         if (state.shadow_batches.empty() || !bind_scene_geometry(cmd))
                         {
                             return;
                         }

                         const uint32_t offset =
                             static_cast<uint32_t>(state.depth_batches.size() + state.fwd_batches.size());
                         for (const ShadowDraw& draw : state.shadow_draws)
                         {
                             if (draw.view.cascade != cascade)
                             {
                                 continue;
                             }
                             cmd.set_viewport(draw.view.x, draw.view.y, draw.view.size, draw.view.size);
                             const PipelineEntry*   current = nullptr;
                             Optional<ShaderBinder> binder;
                             for (uint32_t i = draw.first_batch; i < draw.first_batch + draw.batch_count; ++i)
                             {
                                 const DrawBatch& batch = state.shadow_batches[i];
                                 if (batch.pipeline != current)
                                 {
                                     current = batch.pipeline;
                                     binder.emplace(cmd, *current);
                                     binder->uniform_buffer("g_frame", draw.frame.buffer, draw.frame.offset);
                                     bind_instances(state, *binder);
                                 }
                                 cmd.set_front_face(batch.mirrored);
                                 cmd.set_depth_bias(1.0f, 1.5f, cascade);
                                 if (batch.material)
                                 {
                                     binder->uniform_buffer("g_material", batch.material->get_params_buffer());
                                 }
                                 cmd.draw_indexed_primitives_indirect(
                                     state.frame_buffers().draw_args.get(),
                                     (offset + i) * static_cast<uint32_t>(sizeof(DrawIndexedArguments)));
                             }
                         }
                     });
}

} // namespace

ShadowAtlases add_shadow_passes(SceneView& view, RGBuilder& builder, const DrawHandles& draws)
{
    ViewState&    state = view.state();
    ShadowAtlases atlases;
    for (const bool cascade : {true, false})
    {
        const bool needed =
            draws.args.is_valid() && std::any_of(state.shadow_draws.begin(), state.shadow_draws.end(),
                                                 [&](const ShadowDraw& d) { return d.view.cascade == cascade; });
        if (!needed)
        {
            continue;
        }
        RGTextureDesc desc;
        desc.width             = k_shadow_atlas;
        desc.height            = k_shadow_atlas;
        desc.format            = GRIPixelFormat::Depth32Float;
        RGTextureHandle& atlas = cascade ? atlases.cascades : atlases.local;
        atlas                  = builder.create_texture(cascade ? "shadow_cascades" : "shadow_local", desc);
        add_atlas_pass(state, builder, atlas, cascade, draws);
    }
    return atlases;
}

} // namespace Ignis
