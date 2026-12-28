#include "igpch.h"
#include "PostPasses.h"
#include "Ignis/Rendering/Core/Renderer.h"
#include "Ignis/Rendering/Core/ShaderBinder.h"
#include "Ignis/Rendering/RenderGraph/RGBuilder.h"

namespace Ignis
{

namespace
{

// A fullscreen pass from one image into another, with four floats of parameters.
void add_image_pass(RGBuilder& builder, const char* name, SharedPtr<Material> material, const char* input_name,
                    RGTextureHandle input, RGTextureHandle output, const Array<float, 4>& params)
{
    builder.read_texture(input);
    builder.write_render_target(0, output, {GRILoadAction::DontCare, GRIStoreAction::Store, {}});
    builder.add_pass(name, RGPassType::Graphics,
                     [material, input_name, input, params](const RGResources& resources, GRICommandList& cmd)
                     {
                         if (!material)
                         {
                             return;
                         }
                         ShaderBinder binder(cmd, *material->get_pipeline_entry());
                         const auto   uniforms =
                             Renderer::get_frame_allocator().allocate(params.data(), sizeof(float) * 4);
                         binder.uniform_buffer("g_params", uniforms.buffer, uniforms.offset);
                         binder.texture(input_name, resources.get(input));
                         cmd.draw_primitives(3);
                     });
}

} // namespace

void add_post_passes(SceneView& view, const PostSettings& settings, RGBuilder& builder, RGTextureHandle color,
                     RGTextureHandle target)
{
    const ViewState&         state       = view.state();
    const GlobalEngineCache& cache       = Renderer::get_global_cache();
    const bool               passthrough = view.debug_mode != 0;
    const bool               sharpen     = state.temporal;
    const float              dither      = view.dither ? 1.0f : 0.0f;

    const RGTextureHandle developed =
        sharpen ? builder.create_texture("developed", {state.width, state.height, GRIPixelFormat::RGBA16Float})
                : target;
    add_image_pass(
        builder, "Develop", cache.get_develop_material(passthrough, sharpen), "g_hdr", color, developed,
        {settings.exposure, dither, static_cast<float>(settings.tonemapper), static_cast<float>(settings.agx_look)});
    if (sharpen)
    {
        add_image_pass(builder, "Output", cache.get_output_material(passthrough), "g_image", developed, target,
                       {view.sharpness, dither, 0.0f, 0.0f});
    }
}

} // namespace Ignis
