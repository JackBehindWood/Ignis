#include "igpch.h"
#include "PostPasses.h"
#include "ExposurePass.h"
#include "Ignis/Rendering/Core/Renderer.h"
#include "Ignis/Rendering/Core/ShaderBinder.h"
#include "Ignis/Rendering/RenderGraph/RGBuilder.h"

namespace Ignis
{

namespace
{

// What a fullscreen pass takes, in rows of four as its constant buffer reads them.
using PassParams = Array<float, 24>;

// A fullscreen pass from one image into another, with four floats of parameters.
void add_image_pass(RGBuilder& builder, const char* name, SharedPtr<Material> material, const char* input_name,
                    RGTextureHandle input, RGTextureHandle output, const PassParams& params,
                    RGBufferHandle exposure = {}, const RGBindingSet& published = {})
{
    builder.read(published);
    builder.read_texture(input);
    if (exposure.is_valid())
    {
        builder.read_storage_buffer(exposure);
    }
    builder.write_render_target(0, output, {GRILoadAction::DontCare, GRIStoreAction::Store, {}});
    builder.add_pass(
        name, RGPassType::Graphics,
        [material, input_name, input, params, exposure, published](const RGResources& resources, GRICommandList& cmd)
        {
            if (!material)
            {
                return;
            }
            ShaderBinder binder(cmd, *material->get_pipeline_entry());
            const auto   uniforms =
                Renderer::get_frame_allocator().allocate(params.data(), sizeof(float) * params.size());
            binder.uniform_buffer("g_params", uniforms.buffer, uniforms.offset);
            binder.texture(input_name, resources.get(input));
            if (exposure.is_valid())
            {
                binder.storage_buffer("g_exposure", resources.get(exposure));
            }
            for (const RGBinding& binding : published)
            {
                if (binding.constants)
                {
                    binder.uniform_buffer(binding.name, binding.constants, binding.offset);
                }
                else if (GRITexture2D* texture = resources.try_get(binding.texture))
                {
                    binder.texture(binding.name, texture);
                }
            }
            cmd.draw_primitives(3);
        });
}

} // namespace

void add_post_passes(SceneView& view, RGBuilder& builder, RGTextureHandle color, RGBufferHandle exposure,
                     const RGBindingSet& published, RGTextureHandle target)
{
    const ViewState&         state       = view.state();
    const GlobalEngineCache& cache       = Renderer::get_global_cache();
    const bool               passthrough = view.replaces_image();
    const uint32_t           shown       = view.post_debug_mode();
    const bool               sharpen     = state.temporal;

    const RGTextureHandle developed =
        sharpen ? builder.create_texture("developed", {state.width, state.height, GRIPixelFormat::RGBA16Float})
                : target;
    const PassParams develop{state.develop.exposure,
                             static_cast<float>(state.develop.tonemapper),
                             static_cast<float>(state.develop.agx_look),
                             state.adapting ? 1.0f : 0.0f,
                             Math::log2(state.pre_exposure),
                             shown == 2 ? 1.0f : 0.0f};
    add_image_pass(builder, "Develop", cache.get_develop_material(passthrough, sharpen), "g_hdr", color, developed,
                   develop, exposure, published);
    if (sharpen)
    {
        add_image_pass(builder, "Output", cache.get_output_material(passthrough), "g_image", developed, target,
                       {view.sharpness}, {}, published);
    }
}

} // namespace Ignis
