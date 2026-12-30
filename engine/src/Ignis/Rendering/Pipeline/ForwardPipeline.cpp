#include "igpch.h"
#include "ForwardPipeline.h"
#include "Ignis/Rendering/Passes/DepthPrePass.h"
#include "Ignis/Rendering/RenderGraph/RGBuilder.h"

namespace Ignis
{

GeometryHandles ForwardPipeline::add_geometry(SceneView& view, RGBuilder& builder, const PipelineInputs& inputs)
{
    const auto [color, depth, draws, gpu_visible, lighting] = inputs;
    ViewState& state                                        = view.state();
    if (!state.needs.surfaces)
    {
        add_depth_prepass(view, builder, depth, draws, gpu_visible, state.frame);
        return {};
    }
    GeometryHandles geometry;
    geometry.normal =
        state.samples > 1
            ? builder.create_texture("screen_normal_samples",
                                     {state.width, state.height, GRIPixelFormat::RGB10A2Unorm, 1, state.samples})
            : builder.import_texture("screen_normal", state.screen_normal_rt.get());
    add_surface_prepass(view, builder, depth, geometry.normal, draws, gpu_visible);
    add_depth_fill(view, builder, depth, draws,
                   [](const Material& material) { return material.get_prepass_entry() != nullptr; });
    return geometry;
}

void ForwardPipeline::add_lighting(SceneView& view, const RenderScene& rs, RGBuilder& builder,
                                   const PipelineInputs& inputs, const GeometryHandles&)
{
    const auto [color, depth, draws, gpu_visible, lighting] = inputs;

    builder.read_texture(depth);
    read_lighting(builder, lighting);
    read_draws(builder, draws);
    builder.write_render_target(0, color,
                                RGColorAttachmentDesc::clear({0.0f, 0.0f, 0.0f, view.sky_behind ? 1.0f : 0.0f}));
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
