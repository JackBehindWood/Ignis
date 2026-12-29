#include "igpch.h"
#include "TemporalPass.h"
#include "Ignis/Rendering/Core/Renderer.h"
#include "Ignis/Rendering/Core/ShaderBinder.h"
#include "Ignis/Rendering/Passes/DeferredLightingPass.h"
#include "Ignis/Rendering/Pipeline/Jitter.h"
#include "Ignis/Rendering/RenderGraph/RGBuilder.h"

namespace Ignis
{

namespace
{

struct TemporalParams
{
    Math::Mat4f inverse_view_projection;
    Math::Mat4f reprojection;
    Math::Mat4f previous_view_projection;
    Math::Vec4f previous_depth_plane;
    Math::Vec4f depth_plane;
    float       size[2];
    float       inverse_size[2];
    float       jitter_pixels[2];
    float       jitter_ndc[2];
    float       exposure;
    float       history_valid;
    float       history_scale; // from the history's pre-exposure to this frame's
    float       _pad;
};

float exposure_factor(const ViewState& state)
{
    return std::exp2(state.post.exposure);
}

} // namespace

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

RGTextureHandle add_temporal_pass(SceneView& view, const RenderScene& rs, RGBuilder& builder, RGTextureHandle color,
                                  RGTextureHandle depth, const MotionHandles& motion)
{
    ViewState& state = view.state();

    const RGTextureDesc           color_desc{state.width, state.height, GRIPixelFormat::RGBA16Float};
    const RGTextureDesc           depth_desc{state.width, state.height, GRIPixelFormat::R16Float};
    const RGHistoryTextureHandles history = builder.import_history("taa_color", state.color_history, color_desc);
    const RGHistoryTextureHandles depths  = builder.import_history("taa_depth", state.depth_history, depth_desc);

    const bool shows_accumulation =
        view.debug_mode >= k_first_temporal_debug_mode && view.debug_mode < k_bloom_debug_mode;
    const uint32_t  debug_view = shows_accumulation ? view.debug_mode - k_first_temporal_debug_mode + 1 : 0;
    RGTextureHandle debug;

    builder.read_texture(color);
    builder.read_texture(depth);
    builder.read_texture(motion.velocity);
    builder.read_texture(motion.reactive);
    builder.read_texture(history.previous);
    builder.read_texture(depths.previous);
    builder.write_render_target(0, history.current, {GRILoadAction::DontCare, GRIStoreAction::Store, {}});
    builder.write_render_target(1, depths.current, {GRILoadAction::DontCare, GRIStoreAction::Store, {}});
    if (debug_view != 0)
    {
        debug = builder.create_texture("taa_debug", color_desc);
        builder.write_render_target(2, debug, {GRILoadAction::DontCare, GRIStoreAction::Store, {}});
    }

    const Math::Mat4f& v           = rs.camera.view;
    const Math::Vec3f  eye         = rs.camera.position;
    Math::Mat4f        from_camera = Math::Mat4f::identity();
    from_camera.m[12]              = eye.x;
    from_camera.m[13]              = eye.y;
    from_camera.m[14]              = eye.z;

    TemporalParams params{};
    params.inverse_view_projection  = inverse_view_projection_at_camera(rs.camera, state.jitter);
    params.reprojection             = state.previous_view_projection * from_camera;
    params.previous_view_projection = state.previous_view_projection;
    params.previous_depth_plane     = state.previous_depth_plane;
    params.previous_depth_plane.w += state.previous_depth_plane.x * eye.x + state.previous_depth_plane.y * eye.y +
                                     state.previous_depth_plane.z * eye.z;
    params.depth_plane         = {v.m[2], v.m[6], v.m[10], 0.0f};
    const float       width    = static_cast<float>(state.width);
    const float       height   = static_cast<float>(state.height);
    const Math::Vec2f pixels   = jitter_pixels(state.jitter_frame - 1);
    params.size[0]             = width;
    params.size[1]             = height;
    params.inverse_size[0]     = 1.0f / width;
    params.inverse_size[1]     = 1.0f / height;
    params.jitter_pixels[0]    = pixels.x;
    params.jitter_pixels[1]    = pixels.y;
    params.jitter_ndc[0]       = state.jitter.x;
    params.jitter_ndc[1]       = state.jitter.y;
    params.exposure            = exposure_factor(state);
    params.history_scale       = state.pre_exposure / state.history_pre_exposure;
    state.history_pre_exposure = state.pre_exposure;
    params.history_valid       = history.previous_valid && depths.previous_valid ? 1.0f : 0.0f;

    builder.add_pass("Temporal", RGPassType::Graphics,
                     [params, color, depth, motion, previous = history.previous, previous_depth = depths.previous,
                      debug_view](const RGResources& resources, GRICommandList& cmd)
                     {
                         const SharedPtr<Material> material =
                             Renderer::get_global_cache().get_temporal_material(debug_view);
                         if (!material)
                         {
                             return;
                         }
                         ShaderBinder binder(cmd, *material->get_pipeline_entry());
                         const auto   uniforms = Renderer::get_frame_allocator().allocate(&params, sizeof(params));
                         binder.uniform_buffer("g_temporal", uniforms.buffer, uniforms.offset);
                         binder.texture("g_current", resources.get(color));
                         binder.texture("g_scene_depth", resources.get(depth));
                         binder.texture("g_velocity", resources.get(motion.velocity));
                         binder.texture("g_reactive", resources.get(motion.reactive));
                         binder.texture("g_history", resources.get(previous));
                         binder.texture("g_history_depth", resources.get(previous_depth));
                         cmd.draw_primitives(3);
                     });
    return debug_view != 0 ? debug : history.current;
}

} // namespace Ignis
