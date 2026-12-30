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

} // namespace Ignis
