#include "igpch.h"
#include "DeferredPipeline.h"
#include "Ignis/Rendering/Passes/DeferredLightingPass.h"
#include "Ignis/Rendering/Passes/DepthPrePass.h"
#include "Ignis/Rendering/RenderGraph/RGBuilder.h"

namespace Ignis
{

void DeferredPipeline::add_passes(SceneView& view, const RenderScene& rs, RGBuilder& builder,
                                  const PipelineInputs& inputs)
{
    const auto [color, depth, draws, gpu_visible, lighting] = inputs;

    add_depth_prepass(view, builder, depth, draws, gpu_visible);
    const GBufferHandles gbuffer = add_gbuffer_pass(view, builder, color, depth, draws);

    // The material channel views are done once the G-buffer pass has written them.
    const bool material_view = view.debug_mode >= 1 && view.debug_mode <= 6;
    if (!material_view)
    {
        add_deferred_lighting_pass(view, rs, builder, color, depth, gbuffer, lighting);
    }

    read_lighting(builder, lighting);
    read_draws(builder, draws);
    builder.write_render_target(0, color, {GRILoadAction::Load, GRIStoreAction::Store, {}});
    builder.write_depth_stencil(depth, {GRILoadAction::Load, GRIStoreAction::Store, k_far_depth});
    builder.add_pass(
        "ForwardOverlay", RGPassType::Graphics,
        [&view, lighting, sky = make_sky_draw(view, rs, lighting),
         environment = scene_environment(view, rs, lighting)](const RGResources& resources, GRICommandList& cmd)
        {
            draw_lit_batches(view, resources, cmd, lighting, environment, LitBatches::WithoutGBuffer);
            draw_scene_sky(sky, resources, cmd);
            draw_lit_batches(view, resources, cmd, lighting, environment, LitBatches::Blended);
        });
}

} // namespace Ignis
