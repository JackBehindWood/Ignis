#include "igpch.h"
#include "Denoiser.h"
#include "Ignis/Rendering/Core/Renderer.h"
#include "Ignis/Rendering/Core/ShaderBinder.h"
#include "Ignis/Rendering/Passes/DeferredLightingPass.h"
#include "Ignis/Rendering/Pipeline/RenderScene.h"
#include "Ignis/Rendering/RenderGraph/RGBuilder.h"
#include "Ignis/Rendering/Modules/Bounce/Reprojection.h"

#include "Ignis/Rendering/Modules/Bounce/BouncePipelines.h"

namespace Ignis
{

namespace
{

struct DenoiseParams
{
    Math::Mat4f inverse_view_projection;
    Math::Mat4f reprojection;
    Math::Vec4f previous_depth_plane;
    Math::Vec4f camera_forward;
    float       jitter_ndc[2];
    uint32_t    size[2];
    uint32_t    half_size[2];
    uint32_t    offset[2];
    uint32_t    frame;
    uint32_t    history_valid;
    uint32_t    kind;
    uint32_t    scale;
    float       history_scale;
    uint32_t    second; // whether the second signal holds anything
};

void bind_params(ShaderBinder& binder, const DenoiseParams& params)
{
    const auto uniforms = Renderer::get_frame_allocator().allocate(&params, sizeof(params));
    binder.uniform_buffer("g_params", uniforms.buffer, uniforms.offset);
}

} // namespace

DenoisedSignals add_denoise_passes(SceneView& view, const RenderScene& rs, RGBuilder& builder,
                                   const BouncePipelines& owned, const DenoisedSignals& traced,
                                   const ScreenInputs& inputs, RGTextureHandle velocity, DenoiserHistory& history,
                                   const uint32_t (&offset)[2], DenoiseKind kind)
{
    ViewState&             state     = view.state();
    const DenoisePipelines pipelines = owned.denoise;

    DenoiseParams params{};
    params.inverse_view_projection   = inverse_view_projection_at_camera(rs.camera, state.jitter);
    const ReprojectionConstants last = make_reprojection(state, rs.camera);
    params.reprojection              = last.reprojection;
    params.previous_depth_plane      = last.previous_depth_plane;
    const Math::Mat4f& v             = rs.camera.view;
    params.camera_forward            = {v.m[2], v.m[6], v.m[10], 0.0f};
    params.jitter_ndc[0]             = state.jitter.x;
    params.jitter_ndc[1]             = state.jitter.y;
    params.size[0]                   = state.width;
    params.size[1]                   = state.height;
    const ScreenSampling sampling    = screen_sampling(view);
    const ScreenGrid     grid =
        screen_grid(view, kind == DenoiseKind::Reflections ? sampling.reflection_scale : sampling.scale);
    params.half_size[0] = grid.size[0];
    params.half_size[1] = grid.size[1];
    params.scale        = grid.scale;
    params.offset[0]    = offset[0];
    params.offset[1]    = offset[1];
    params.frame        = state.noise_frame;
    params.kind         = static_cast<uint32_t>(kind);
    params.second       = kind == DenoiseKind::Reflections || rs.settings.get<ScreenEffectSettings>().gi ? 1 : 0;

    const RGTextureDesc desc{params.half_size[0], params.half_size[1], GRIPixelFormat::RGBA16Float, 1, 1, true};
    const RGHistoryTextureHandles open   = builder.import_history("denoised", history.signal, desc);
    const RGHistoryTextureHandles fast   = builder.import_history("denoise_fast", history.fast, desc);
    const RGHistoryTextureHandles bounce = builder.import_history("denoised_bounce", history.bounce, desc);
    const RGHistoryTextureHandles fast_bounce =
        builder.import_history("denoise_fast_bounce", history.fast_bounce, desc);
    const RGHistoryTextureHandles meta = builder.import_history("denoise_meta", history.meta, desc);
    const DenoisedSignals         accumulated{builder.create_texture("denoise_open", desc),
                                              builder.create_texture("denoise_bounce", desc)};
    params.history_valid = open.previous_valid && fast.previous_valid && bounce.previous_valid &&
                           fast_bounce.previous_valid && meta.previous_valid;
    params.history_scale = params.history_valid ? state.pre_exposure / history.pre_exposure : 1.0f;
    history.pre_exposure = state.pre_exposure;

    for (const RGTextureHandle texture :
         {inputs.depth, inputs.normal, velocity, traced.open, traced.bounce, open.previous, fast.previous,
          bounce.previous, fast_bounce.previous, meta.previous})
    {
        builder.read_storage_texture(texture);
    }
    for (const RGTextureHandle texture :
         {accumulated.open, accumulated.bounce, fast.current, fast_bounce.current, meta.current})
    {
        builder.write_storage_texture(texture);
    }
    builder.add_compute_pass("DenoiseTemporal",
                             [params, inputs, velocity, traced, accumulated, open, fast, bounce, fast_bounce, meta,
                              pipeline = pipelines.temporal](const RGResources& resources, GRICommandList& cmd)
                             {
                                 if (!pipeline)
                                 {
                                     return;
                                 }
                                 ShaderBinder binder(cmd, *pipeline);
                                 bind_params(binder, params);
                                 const auto bind = [&](const char* name, RGTextureHandle texture)
                                 { binder.storage_texture(name, resources.get(texture)); };
                                 bind("g_depth", inputs.depth);
                                 bind("g_normal", inputs.normal);
                                 bind("g_velocity", velocity);
                                 bind("g_signal", traced.open);
                                 bind("g_bounce", traced.bounce);
                                 bind("g_history", open.previous);
                                 bind("g_history_bounce", bounce.previous);
                                 bind("g_fast", fast.previous);
                                 bind("g_fast_bounce", fast_bounce.previous);
                                 bind("g_meta", meta.previous);
                                 bind("g_out_signal", accumulated.open);
                                 bind("g_out_bounce", accumulated.bounce);
                                 bind("g_out_fast", fast.current);
                                 bind("g_out_fast_bounce", fast_bounce.current);
                                 bind("g_out_meta", meta.current);
                                 cmd.dispatch((params.half_size[0] + 7) / 8, (params.half_size[1] + 7) / 8, 1);
                             });

    for (const RGTextureHandle texture : {inputs.depth, inputs.normal, accumulated.open, accumulated.bounce,
                                          fast.current, fast_bounce.current, meta.current})
    {
        builder.read_storage_texture(texture);
    }
    builder.write_storage_texture(open.current);
    builder.write_storage_texture(bounce.current);
    builder.add_compute_pass("DenoiseSpatial",
                             [params, inputs, accumulated, open, fast, bounce, fast_bounce, meta,
                              pipeline = pipelines.spatial](const RGResources& resources, GRICommandList& cmd)
                             {
                                 if (!pipeline)
                                 {
                                     return;
                                 }
                                 ShaderBinder binder(cmd, *pipeline);
                                 bind_params(binder, params);
                                 const auto bind = [&](const char* name, RGTextureHandle texture)
                                 { binder.storage_texture(name, resources.get(texture)); };
                                 bind("g_depth", inputs.depth);
                                 bind("g_normal", inputs.normal);
                                 bind("g_signal", accumulated.open);
                                 bind("g_bounce", accumulated.bounce);
                                 bind("g_fast", fast.current);
                                 bind("g_fast_bounce", fast_bounce.current);
                                 bind("g_meta", meta.current);
                                 bind("g_out_signal", open.current);
                                 bind("g_out_bounce", bounce.current);
                                 cmd.dispatch((params.half_size[0] + 7) / 8, (params.half_size[1] + 7) / 8, 1);
                             });
    return {open.current, bounce.current, meta.current};
}

} // namespace Ignis
