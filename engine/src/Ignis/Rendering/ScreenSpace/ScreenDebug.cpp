#include "igpch.h"
#include "ScreenDebug.h"
#include "Ignis/Rendering/Core/Renderer.h"
#include "Ignis/Rendering/Core/ShaderBinder.h"
#include "Ignis/Rendering/Pipeline/SceneView.h"
#include "Ignis/Rendering/RenderGraph/RGBuilder.h"

namespace Ignis
{

namespace
{

struct DebugParams
{
    uint32_t size[2];
    uint32_t mode;
    uint32_t found;
    uint32_t scale;
    float    exposure;
    uint32_t offset[2];
};

} // namespace

RGTextureHandle add_screen_debug_pass(SceneView& view, RGBuilder& builder, const ScreenInputs& inputs,
                                      const ScreenLightingHandles& screen)
{
    const ViewState& state = view.state();
    // The history shown is the occlusion's where it ran, else the reflections'.
    const ScreenSampling sampling = screen_sampling(view);
    const ScreenGrid grid = screen_grid(view, screen.indirect.is_valid() ? sampling.scale : sampling.reflection_scale);

    DebugParams params{};
    params.size[0]   = state.width;
    params.size[1]   = state.height;
    params.mode      = view.screen_debug_mode();
    params.found     = (screen.bent.is_valid() ? 1u : 0u) | (screen.specular.is_valid() ? 2u : 0u) |
                       (screen.meta.is_valid() ? 4u : 0u);
    params.scale     = grid.scale;
    params.exposure  = std::exp2(state.post.exposure); // what is left after pre-exposure
    params.offset[0] = grid.offset[0];
    params.offset[1] = grid.offset[1];

    const RGTextureHandle out =
        builder.create_texture("screen_debug", {state.width, state.height, GRIPixelFormat::RGBA16Float, 1, 1, true});
    // What is missing is never read, so any texture fills its slot.
    const auto or_normal = [&](RGTextureHandle texture) { return texture.is_valid() ? texture : inputs.normal; };
    const Array<Pair<const char*, RGTextureHandle>, 5> reads{{{"g_normal", inputs.normal},
                                                              {"g_indirect", or_normal(screen.indirect)},
                                                              {"g_bent", or_normal(screen.bent)},
                                                              {"g_specular", or_normal(screen.specular)},
                                                              {"g_meta", or_normal(screen.meta)}}};
    for (const auto& [name, texture] : reads)
    {
        builder.read_storage_texture(texture);
    }
    builder.write_storage_texture(out);
    builder.add_compute_pass("ScreenDebug",
                             [params, reads, out, pipeline = Renderer::get_global_cache().get_screen_debug_pipeline()](
                                 const RGResources& resources, GRICommandList& cmd)
                             {
                                 if (!pipeline)
                                 {
                                     return;
                                 }
                                 ShaderBinder binder(cmd, *pipeline);
                                 const auto   uniforms =
                                     Renderer::get_frame_allocator().allocate(&params, sizeof(params));
                                 binder.uniform_buffer("g_params", uniforms.buffer, uniforms.offset);
                                 for (const auto& [name, texture] : reads)
                                 {
                                     binder.storage_texture(name, resources.get(texture));
                                 }
                                 binder.storage_texture("g_out", resources.get(out));
                                 cmd.dispatch((params.size[0] + 7) / 8, (params.size[1] + 7) / 8, 1);
                             });
    return out;
}

} // namespace Ignis
