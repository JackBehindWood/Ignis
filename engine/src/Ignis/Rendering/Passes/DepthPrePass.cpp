#include "igpch.h"
#include "DepthPrePass.h"
#include "Ignis/Rendering/Core/ShaderBinder.h"
#include "Ignis/Rendering/RenderGraph/RGBuilder.h"

namespace Ignis
{

void add_depth_prepass(SceneView& view, RGBuilder& builder, RGTextureHandle depth, const DrawHandles& draws,
                       RGBufferHandle gpu_visible, const FrameUniformAllocator::Allocation& frame)
{
    ViewState& state = view.state();
    if (gpu_visible.is_valid())
    {
        builder.read_storage_buffer(gpu_visible);
    }
    read_draws(builder, draws);
    builder.write_depth_stencil(depth, {GRILoadAction::Clear, GRIStoreAction::Store, k_far_depth});
    builder.add_pass("DepthPrePass", RGPassType::Graphics,
                     [&view, &state, frame](const RGResources&, GRICommandList& cmd)
                     {
                         if (state.depth_batches.empty() || !state.frame_buffers().entity_data ||
                             !state.frame_buffers().visible_indices)
                         {
                             return;
                         }
                         if (!bind_scene_geometry(cmd))
                         {
                             return;
                         }
                         const PipelineEntry*   current = nullptr;
                         Optional<ShaderBinder> binder;
                         for (uint32_t i = 0; i < static_cast<uint32_t>(state.depth_batches.size()); ++i)
                         {
                             const DrawBatch& batch = state.depth_batches[i];
                             if (batch.pipeline != current)
                             {
                                 current = batch.pipeline;
                                 binder.emplace(cmd, *current);
                                 binder->uniform_buffer("g_frame", frame.buffer, frame.offset);
                                 bind_instances(state, *binder);
                             }
                             cmd.set_front_face(batch.mirrored);
                             if (batch.material)
                             {
                                 binder->uniform_buffer("g_material", batch.material->get_params_buffer());
                             }
                             cmd.draw_indexed_primitives_indirect(
                                 state.frame_buffers().draw_args.get(),
                                 i * static_cast<uint32_t>(sizeof(DrawIndexedArguments)));
                         }
                     });
}

} // namespace Ignis
