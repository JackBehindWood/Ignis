#include "igpch.h"
#include "Denoiser.h"
#include "Ignis/Rendering/Core/Renderer.h"
#include "Ignis/Rendering/Core/ShaderBinder.h"
#include "Ignis/Rendering/Passes/DeferredLightingPass.h"
#include "Ignis/Rendering/Pipeline/RenderScene.h"
#include "Ignis/Rendering/RenderGraph/RGBuilder.h"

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
    uint32_t    _pad[2];
};

void bind_params(ShaderBinder& binder, const DenoiseParams& params)
{
    const auto uniforms = Renderer::get_frame_allocator().allocate(&params, sizeof(params));
    binder.uniform_buffer("g_params", uniforms.buffer, uniforms.offset);
}

} // namespace

RGTextureHandle add_denoise_passes(SceneView& view, const RenderScene& rs, RGBuilder& builder, RGTextureHandle signal,
                                   const ScreenInputs& inputs, RGTextureHandle velocity, DenoiserHistory& history,
                                   const uint32_t (&offset)[2])
{
    ViewState&             state     = view.state();
    const DenoisePipelines pipelines = Renderer::get_global_cache().get_denoise_pipelines();

    DenoiseParams params{};
    params.inverse_view_projection = inverse_view_projection_at_camera(rs.camera, state.jitter);
    const Math::Vec3f eye          = rs.camera.position;
    Math::Mat4f       from_camera  = Math::Mat4f::identity();
    from_camera.m[12]              = eye.x;
    from_camera.m[13]              = eye.y;
    from_camera.m[14]              = eye.z;
    params.reprojection            = state.previous_view_projection * from_camera;
    params.previous_depth_plane    = state.previous_depth_plane;
    params.previous_depth_plane.w += state.previous_depth_plane.x * eye.x + state.previous_depth_plane.y * eye.y +
                                     state.previous_depth_plane.z * eye.z;
    const Math::Mat4f& v  = rs.camera.view;
    params.camera_forward = {v.m[2], v.m[6], v.m[10], 0.0f};
    params.jitter_ndc[0]  = state.jitter.x;
    params.jitter_ndc[1]  = state.jitter.y;
    params.size[0]        = state.width;
    params.size[1]        = state.height;
    params.half_size[0]   = (state.width + 1) / 2;
    params.half_size[1]   = (state.height + 1) / 2;
    params.offset[0]      = offset[0];
    params.offset[1]      = offset[1];
    params.frame          = state.noise_frame;

    const RGTextureDesc desc{params.half_size[0], params.half_size[1], GRIPixelFormat::RGBA16Float, 1, 1, true};
    const RGHistoryTextureHandles filtered    = builder.import_history("denoised", history.signal, desc);
    const RGHistoryTextureHandles fast        = builder.import_history("denoise_fast", history.fast, desc);
    const RGHistoryTextureHandles meta        = builder.import_history("denoise_meta", history.meta, desc);
    const RGTextureHandle         accumulated = builder.create_texture("denoise_accumulated", desc);
    params.history_valid                      = filtered.previous_valid && fast.previous_valid && meta.previous_valid;

    for (const RGTextureHandle texture :
         {inputs.depth, inputs.normal, velocity, signal, filtered.previous, fast.previous, meta.previous})
    {
        builder.read_storage_texture(texture);
    }
    builder.write_storage_texture(accumulated);
    builder.write_storage_texture(fast.current);
    builder.write_storage_texture(meta.current);
    builder.add_compute_pass("DenoiseTemporal",
                             [params, inputs, velocity, signal, accumulated, filtered, fast, meta,
                              pipeline = pipelines.temporal](const RGResources& resources, GRICommandList& cmd)
                             {
                                 if (!pipeline)
                                 {
                                     return;
                                 }
                                 ShaderBinder binder(cmd, *pipeline);
                                 bind_params(binder, params);
                                 binder.storage_texture("g_depth", resources.get(inputs.depth));
                                 binder.storage_texture("g_normal", resources.get(inputs.normal));
                                 binder.storage_texture("g_velocity", resources.get(velocity));
                                 binder.storage_texture("g_signal", resources.get(signal));
                                 binder.storage_texture("g_history", resources.get(filtered.previous));
                                 binder.storage_texture("g_fast", resources.get(fast.previous));
                                 binder.storage_texture("g_meta", resources.get(meta.previous));
                                 binder.storage_texture("g_out_signal", resources.get(accumulated));
                                 binder.storage_texture("g_out_fast", resources.get(fast.current));
                                 binder.storage_texture("g_out_meta", resources.get(meta.current));
                                 cmd.dispatch((params.half_size[0] + 7) / 8, (params.half_size[1] + 7) / 8, 1);
                             });

    for (const RGTextureHandle texture : {inputs.depth, accumulated, fast.current, meta.current})
    {
        builder.read_storage_texture(texture);
    }
    builder.write_storage_texture(filtered.current);
    builder.add_compute_pass("DenoiseSpatial",
                             [params, inputs, accumulated, filtered, fast, meta,
                              pipeline = pipelines.spatial](const RGResources& resources, GRICommandList& cmd)
                             {
                                 if (!pipeline)
                                 {
                                     return;
                                 }
                                 ShaderBinder binder(cmd, *pipeline);
                                 bind_params(binder, params);
                                 binder.storage_texture("g_depth", resources.get(inputs.depth));
                                 binder.storage_texture("g_signal", resources.get(accumulated));
                                 binder.storage_texture("g_fast", resources.get(fast.current));
                                 binder.storage_texture("g_meta", resources.get(meta.current));
                                 binder.storage_texture("g_out_signal", resources.get(filtered.current));
                                 cmd.dispatch((params.half_size[0] + 7) / 8, (params.half_size[1] + 7) / 8, 1);
                             });
    return filtered.current;
}

} // namespace Ignis
