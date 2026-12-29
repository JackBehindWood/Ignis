#include "igpch.h"
#include "DepthPrePass.h"
#include "Ignis/Rendering/Core/Renderer.h"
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

namespace
{

// The colour pass's opaque batches, with whichever pipeline `pipeline_of` picks for each; none skips it.
template <typename PipelineOf>
void draw_opaque_batches(ViewState& state, GRICommandList& cmd, const PipelineOf& pipeline_of)
{
    if (state.fwd_batches.empty() || !state.frame_buffers().entity_data || !state.frame_buffers().visible_indices ||
        !bind_scene_geometry(cmd))
    {
        return;
    }
    const uint32_t         depth_count = static_cast<uint32_t>(state.depth_batches.size());
    const PipelineEntry*   current     = nullptr;
    Optional<ShaderBinder> binder;
    for (uint32_t i = 0; i < static_cast<uint32_t>(state.fwd_batches.size()); ++i)
    {
        const DrawBatch&     batch    = state.fwd_batches[i];
        const PipelineEntry* pipeline = batch.material->is_transparent() ? nullptr : pipeline_of(*batch.material);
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
        }
        cmd.set_front_face(batch.mirrored);
        binder->uniform_buffer("g_material", batch.material->get_params_buffer()
                                                 ? batch.material->get_params_buffer()
                                                 : Renderer::get_default_material_params());
        cmd.draw_indexed_primitives_indirect(state.frame_buffers().draw_args.get(),
                                             (depth_count + i) * static_cast<uint32_t>(sizeof(DrawIndexedArguments)));
    }
}

} // namespace

void add_surface_prepass(SceneView& view, RGBuilder& builder, RGTextureHandle depth, RGTextureHandle normal,
                         const DrawHandles& draws, RGBufferHandle gpu_visible)
{
    ViewState& state = view.state();
    if (gpu_visible.is_valid())
    {
        builder.read_storage_buffer(gpu_visible);
    }
    read_draws(builder, draws);
    builder.write_render_target(0, normal, RGColorAttachmentDesc::clear({0.0f, 0.0f, 0.0f, 1.0f}));
    builder.write_depth_stencil(depth, {GRILoadAction::Clear, GRIStoreAction::Store, k_far_depth});
    builder.add_pass(
        "SurfacePrePass", RGPassType::Graphics, [&state](const RGResources&, GRICommandList& cmd)
        { draw_opaque_batches(state, cmd, [](const Material& material) { return material.get_prepass_entry(); }); });
}

void add_depth_fill(SceneView& view, RGBuilder& builder, RGTextureHandle depth, const DrawHandles& draws,
                    bool (*drawn)(const Material&))
{
    ViewState& state = view.state();
    const bool any   = std::any_of(state.fwd_batches.begin(), state.fwd_batches.end(), [drawn](const DrawBatch& batch)
                                   { return !batch.material->is_transparent() && !drawn(*batch.material); });
    if (!any)
    {
        return;
    }
    read_draws(builder, draws);
    builder.write_depth_stencil(depth, {GRILoadAction::Load, GRIStoreAction::Store, k_far_depth});
    builder.add_pass("DepthFill", RGPassType::Graphics,
                     [&state, drawn](const RGResources&, GRICommandList& cmd)
                     {
                         draw_opaque_batches(state, cmd, [drawn](const Material& material)
                                             { return drawn(material) ? nullptr : material.get_depth_entry(); });
                     });
}

} // namespace Ignis
