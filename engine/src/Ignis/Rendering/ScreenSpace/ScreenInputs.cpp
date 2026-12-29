#include "igpch.h"
#include "ScreenInputs.h"
#include "Ignis/Rendering/Pipeline/SceneView.h"
#include "Ignis/Rendering/Core/Renderer.h"
#include "Ignis/Rendering/Core/ShaderBinder.h"
#include "Ignis/Rendering/RenderGraph/RGBuilder.h"

namespace Ignis
{

ScreenInputs add_screen_inputs(SceneView& view, RGBuilder& builder, RGTextureHandle depth, RGTextureHandle normal)
{
    ViewState& state = view.state();
    if (state.samples == 1)
    {
        return {depth, normal};
    }
    const ScreenInputs flat{builder.import_texture("screen_depth", state.screen_depth_rt.get()),
                            builder.import_texture("screen_normal", state.screen_normal_rt.get())};
    builder.read_texture(depth);
    builder.read_texture(normal);
    builder.write_render_target(0, flat.normal, {GRILoadAction::DontCare, GRIStoreAction::Store, {}});
    builder.write_depth_stencil(flat.depth, {GRILoadAction::DontCare, GRIStoreAction::Store, k_far_depth});
    builder.add_pass("ScreenInputs", RGPassType::Graphics,
                     [depth, normal](const RGResources& resources, GRICommandList& cmd)
                     {
                         const SharedPtr<Material> material = Renderer::get_global_cache().get_screen_inputs_material();
                         if (!material)
                         {
                             return;
                         }
                         ShaderBinder binder(cmd, *material->get_pipeline_entry());
                         binder.texture("g_depth", resources.get(depth));
                         binder.texture("g_normal", resources.get(normal));
                         cmd.draw_primitives(3);
                     });
    return flat;
}

ScreenGrid screen_grid(SceneView& view, uint32_t scale)
{
    // Each of a half pixel's four in turn, diagonals first.
    static constexpr uint32_t k_offsets[4][2] = {{0, 0}, {1, 1}, {1, 0}, {0, 1}};
    const ViewState&          state           = view.state();
    ScreenGrid                grid{};
    grid.scale   = scale;
    grid.size[0] = (state.width + grid.scale - 1) / grid.scale;
    grid.size[1] = (state.height + grid.scale - 1) / grid.scale;
    if (grid.scale > 1)
    {
        grid.offset[0] = k_offsets[state.noise_frame % 4][0];
        grid.offset[1] = k_offsets[state.noise_frame % 4][1];
    }
    return grid;
}

ScreenSampling screen_sampling(const SceneView& view)
{
    static constexpr ScreenSampling k_levels[] = {{2, 2, 1, 6, 8, 48}, {2, 2, 2, 8, 12, 48}, {2, 1, 3, 12, 16, 96}};
    ScreenSampling                  sampling   = k_levels[static_cast<uint8_t>(view.screen_quality)];
    if (view.screen_slices)
    {
        sampling.slices = view.screen_slices;
    }
    if (view.screen_steps)
    {
        sampling.steps    = view.screen_steps;
        sampling.gi_steps = view.screen_steps;
    }
    if (view.screen_iterations)
    {
        sampling.iterations = view.screen_iterations;
    }
    return sampling;
}

} // namespace Ignis
