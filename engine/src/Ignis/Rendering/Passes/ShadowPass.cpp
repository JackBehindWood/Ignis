#include "igpch.h"
#include "ShadowPass.h"
#include "Ignis/Rendering/Core/ShaderBinder.h"
#include "Ignis/Rendering/Resources/GlobalEngineCache.h"
#include "Ignis/Rendering/GRI/GRI.h"
#include "Ignis/Rendering/Core/RenderSystem.h"
#include "Ignis/Rendering/Core/Renderer.h"
#include "Ignis/Rendering/RenderGraph/RGBuilder.h"

namespace Ignis
{
namespace
{

void add_atlas_pass(ViewState& state, RGBuilder& builder, RGTextureHandle atlas, bool cascade, const DrawHandles& draws)
{
    if (draws.args.is_valid())
    {
        read_draws(builder, draws);
    }
    // Tiles that are not redrawn keep what they hold.
    builder.write_depth_stencil(atlas, {GRILoadAction::Load, GRIStoreAction::Store, 1.0f});
    builder.add_pass(cascade ? "ShadowCascades" : "ShadowLocal", RGPassType::Graphics,
                     [&state, cascade](const RGResources&, GRICommandList& cmd)
                     {
                         const SharedPtr<Material> clear =
                             Renderer::get_global_cache().get_shadow_clear_material(cascade);
                         const bool geometry = bind_scene_geometry(cmd);
                         for (const ShadowDraw& draw : state.shadow_draws)
                         {
                             if (draw.view.cascade != cascade || draw.cached || !clear)
                             {
                                 continue;
                             }
                             cmd.set_viewport(draw.view.x, draw.view.y, draw.view.size, draw.view.size);
                             cmd.set_graphics_pipeline_state(clear->get_pipeline_state());
                             cmd.set_depth_bias(0.0f, 0.0f, false);
                             cmd.draw_primitives(6, 0);
                             state.shadow_cache.store(draw.view, draw.hash, draw.version);
                             if (!geometry)
                             {
                                 continue;
                             }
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
                                 cmd.draw_indexed_primitives_indirect(
                                     state.frame_buffers().draw_args.get(),
                                     batch.argument * static_cast<uint32_t>(sizeof(DrawIndexedArguments)));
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
        bool     used  = false;
        uint32_t size  = k_shadow_atlas;
        bool     dirty = false;
        for (const ShadowDraw& draw : state.shadow_draws)
        {
            used = used || draw.view.cascade == cascade;
            // Two cascades each way.
            size  = cascade && draw.view.cascade ? 2 * draw.view.size : size;
            dirty = dirty || (draw.view.cascade == cascade && !draw.cached);
        }
        if (!used)
        {
            continue;
        }
        GRITexture2DPtr& target = cascade ? state.shadow_cascade_rt : state.shadow_local_rt;
        if (!target || target->get_width() != size)
        {
            GRITexture2DDesc desc;
            desc.width  = size;
            desc.height = size;
            desc.format = cascade ? GRIPixelFormat::Depth16Unorm : GRIPixelFormat::Depth32Float;
            target      = RenderSystem::get_gri()->create_texture2d(desc);
        }
        RGTextureHandle& atlas = cascade ? atlases.cascades : atlases.local;
        atlas                  = builder.import_texture(cascade ? "shadow_cascades" : "shadow_local", target.get());
        if (dirty)
        {
            add_atlas_pass(state, builder, atlas, cascade, draws);
        }
    }
    return atlases;
}

} // namespace Ignis
