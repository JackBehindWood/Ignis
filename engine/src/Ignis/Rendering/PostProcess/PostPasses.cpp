#include "igpch.h"
#include "PostPasses.h"
#include "ExposurePass.h"
#include "WhiteBalance.h"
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
                    RGBufferHandle exposure = {}, GRITexture2DPtr lut = nullptr, const RGBindingSet& published = {})
{
    builder.read(published);
    builder.read_texture(input);
    if (exposure.is_valid())
    {
        builder.read_storage_buffer(exposure);
    }
    builder.write_render_target(0, output, {GRILoadAction::DontCare, GRIStoreAction::Store, {}});
    builder.add_pass(name, RGPassType::Graphics,
                     [material, input_name, input, params, exposure, lut, published](const RGResources& resources,
                                                                                     GRICommandList&    cmd)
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
                         if (lut)
                         {
                             binder.texture("g_lut", lut.get());
                             // The develop shader's neutral: blending the image with itself changes nothing.
                             binder.texture("g_bloom", resources.get(input));
                         }
                         for (const RGBinding& binding : published)
                         {
                             if (GRITexture2D* texture = resources.try_get(binding.texture))
                             {
                                 binder.texture(binding.name, texture);
                             }
                         }
                         cmd.draw_primitives(3);
                     });
}

} // namespace

void add_post_passes(SceneView& view, const PostSettings& settings, RGBuilder& builder, RGTextureHandle color,
                     RGBufferHandle exposure, const RGBindingSet& published, RGTextureHandle target)
{
    const ViewState&         state       = view.state();
    const GlobalEngineCache& cache       = Renderer::get_global_cache();
    const bool               passthrough = view.replaces_image();
    const uint32_t           shown       = view.post_debug_mode();
    const bool               sharpen     = state.temporal;
    const float              dither      = view.dither ? 1.0f : 0.0f;

    const RGTextureHandle developed =
        sharpen ? builder.create_texture("developed", {state.width, state.height, GRIPixelFormat::RGBA16Float})
                : target;
    // A shader that names a texture needs one bound, used or not.
    const GRITexture2DPtr lut          = state.colour_lut ? state.colour_lut : cache.get_identity_lut();
    const float           lut_strength = state.colour_lut && !passthrough && shown == 0 ? settings.lut_strength : 0.0f;
    const Math::Vec3f     cones        = white_balance_scale(settings.temperature, settings.tint);
    const PassParams      develop{settings.exposure,
                                  shown == 2 ? 0.0f : dither,
                                  static_cast<float>(settings.tonemapper),
                                  static_cast<float>(settings.agx_look),
                                  state.adapting ? 1.0f : 0.0f,
                                  std::log2(state.pre_exposure),
                                  settings.bloom ? settings.bloom_intensity : 0.0f,
                                  settings.vignette,
                                  cones.x,
                                  cones.y,
                                  cones.z,
                                  settings.contrast,
                                  settings.lift.x,
                                  settings.lift.y,
                                  settings.lift.z,
                                  settings.saturation,
                                  settings.gamma.x,
                                  settings.gamma.y,
                                  settings.gamma.z,
                                  lut_strength,
                                  settings.gain.x,
                                  settings.gain.y,
                                  settings.gain.z,
                                  static_cast<float>(shown)};
    add_image_pass(builder, "Develop", cache.get_develop_material(passthrough, sharpen), "g_hdr", color, developed,
                   develop, exposure, lut, published);
    if (sharpen)
    {
        add_image_pass(builder, "Output", cache.get_output_material(passthrough), "g_image", developed, target,
                       {view.sharpness, dither, lut_strength}, {}, lut);
    }
}

} // namespace Ignis
