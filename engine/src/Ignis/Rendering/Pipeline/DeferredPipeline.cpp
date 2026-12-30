#include "igpch.h"
#include "DeferredPipeline.h"
#include "Ignis/Rendering/Passes/DeferredLightingPass.h"
#include "Ignis/Rendering/Passes/DepthPrePass.h"
#include "Ignis/Rendering/RenderGraph/RGBuilder.h"

namespace Ignis
{

GeometryHandles DeferredPipeline::add_geometry(SceneView& view, RGBuilder& builder, const PipelineInputs& inputs)
{
    const auto [color, depth, draws, gpu_visible, lighting] = inputs;

    // No depth pre-pass: Apple GPUs hide surfaces themselves, and it measured slower.
    GeometryHandles geometry;
    geometry.gbuffer = add_gbuffer_pass(view, builder, color, depth, draws,
                                        inputs.lighting.atmosphere.aerial_transmittance, inputs.lighting.fog);
    if (view.state().screen)
    {
        geometry.normal = geometry.gbuffer.normal_roughness;
        add_depth_fill(view, builder, depth, draws,
                       [](const Material& material) { return material.get_gbuffer_entry() != nullptr; });
    }
    return geometry;
}

void DeferredPipeline::add_lighting(SceneView& view, const RenderScene& rs, RGBuilder& builder,
                                    const PipelineInputs& inputs, const GeometryHandles& geometry)
{
    const auto [color, depth, draws, gpu_visible, lighting] = inputs;
    const GBufferHandles& gbuffer                           = geometry.gbuffer;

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
