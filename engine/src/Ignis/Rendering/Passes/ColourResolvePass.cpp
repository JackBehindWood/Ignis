#include "igpch.h"
#include "ColourResolvePass.h"
#include "Ignis/Rendering/Core/Renderer.h"
#include "Ignis/Rendering/Core/ShaderBinder.h"
#include "Ignis/Rendering/Pipeline/SceneView.h"
#include "Ignis/Rendering/RenderGraph/RGBuilder.h"

namespace Ignis
{

RGTextureHandle add_colour_resolve(SceneView& view, float exposure, RGBuilder& builder, RGTextureHandle color)
{
    ViewState&            state = view.state();
    const RGTextureDesc   desc{state.width, state.height, GRIPixelFormat::RGBA16Float};
    const RGTextureHandle flat = builder.create_texture("color_resolved", desc);
    builder.read_texture(color);
    builder.write_render_target(0, flat, {GRILoadAction::DontCare, GRIStoreAction::Store, {}});
    builder.add_pass("ColourResolve", RGPassType::Graphics,
                     [color, exposure](const RGResources& resources, GRICommandList& cmd)
                     {
                         const SharedPtr<Material> material =
                             Renderer::get_global_cache().get_colour_resolve_material();
                         if (!material)
                         {
                             return;
                         }
                         ShaderBinder binder(cmd, *material->get_pipeline_entry());
                         const float  params[4] = {exposure, 0.0f, 0.0f, 0.0f};
                         const auto   uniforms  = Renderer::get_frame_allocator().allocate(params, sizeof(params));
                         binder.uniform_buffer("g_resolve", uniforms.buffer, uniforms.offset);
                         binder.texture("g_hdr", resources.get(color));
                         cmd.draw_primitives(3);
                     });
    return flat;
}

} // namespace Ignis
