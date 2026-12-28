#include "igpch.h"
#include "ForwardPipeline.h"
#include "Ignis/Rendering/Passes/DepthPrePass.h"
#include "Ignis/Rendering/RenderGraph/RGBuilder.h"

namespace Ignis
{

void ForwardPipeline::add_passes(SceneView& view, const RenderScene& rs, RGBuilder& builder,
                                 const PipelineInputs& inputs)
{
    const auto [color, depth, draws, gpu_visible, lighting] = inputs;

    add_depth_prepass(view, builder, depth, draws, gpu_visible, view.state().frame);

    builder.read_texture(depth);
    read_lighting(builder, lighting);
    read_draws(builder, draws);
    builder.write_render_target(0, color, RGColorAttachmentDesc::clear({0.0f, 0.0f, 0.0f, 1.0f}));
    builder.write_depth_stencil(depth, {GRILoadAction::Load, GRIStoreAction::Store, k_far_depth});
    builder.add_pass(
        "ForwardScene", RGPassType::Graphics,
        [&view, lighting, sky = make_sky_draw(view, rs, lighting),
         environment = scene_environment(view, rs, lighting)](const RGResources& resources, GRICommandList& cmd)
        {
            draw_scene_sky(sky, resources, cmd);
            draw_lit_batches(view, resources, cmd, lighting, environment, LitBatches::All);
        });
}

} // namespace Ignis
