#include "igpch.h"
#include "ReflectionPass.h"
#include "Ignis/Rendering/Core/Renderer.h"
#include "Ignis/Rendering/Core/ShaderBinder.h"
#include "Ignis/Rendering/Passes/LitPass.h"
#include "Ignis/Rendering/Passes/DeferredLightingPass.h"
#include "Ignis/Rendering/Pipeline/Jitter.h"
#include "Ignis/Rendering/Pipeline/RenderScene.h"
#include "Ignis/Rendering/RenderGraph/RGBuilder.h"
#include "Ignis/Rendering/Modules/Bounce/Denoiser.h"
#include "Ignis/Rendering/Modules/Bounce/Reprojection.h"
#include "Ignis/Rendering/Modules/Bounce/ScreenTargets.h"

#include "Ignis/Rendering/Modules/Bounce/BouncePipelines.h"

namespace Ignis
{

namespace
{

constexpr float k_brightest = 200.0f; // exposed, well past white; only fireflies reach it

struct ReflectParams
{
    Math::Mat4f inverse_view_projection;
    Math::Mat4f view_projection;
    Math::Mat4f reprojection;
    Math::Vec4f previous_depth_plane;
    Math::Vec4f camera_forward;
    float       jitter_ndc[2];
    uint32_t    size[2];
    uint32_t    half_size[2];
    uint32_t    offset[2];
    uint32_t    frame;
    float       intensity;
    float       max_roughness;
    float       distance;
    float       thickness;
    float       most;
    float       pixel_scale;
    uint32_t    scale;
    uint32_t    iterations;
    uint32_t    reuse;
};

using Bindings = Array<Pair<const char*, RGTextureHandle>, 8>;

// One compute pass over `width` by `height`, its textures bound by name; unused entries are invalid.
void add_reflect_pass(RGBuilder& builder, const char* name, SharedPtr<ComputePipelineEntry> pipeline,
                      const ReflectParams& params, const Bindings& reads, const Bindings& writes, uint32_t width,
                      uint32_t height, const MediaInputs& media = {})
{
    for (const auto& [slot, texture] : reads)
    {
        if (texture.is_valid())
        {
            builder.read_storage_texture(texture);
        }
    }
    for (const auto& [slot, texture] : writes)
    {
        if (texture.is_valid())
        {
            builder.write_storage_texture(texture);
        }
    }
    builder.add_compute_pass(
        name,
        [pipeline, params, reads, writes, width, height, media](const RGResources& resources, GRICommandList& cmd)
        {
            if (!pipeline)
            {
                return;
            }
            ShaderBinder binder(cmd, *pipeline);
            if (media.view)
            {
                bind_media(binder, resources, media);
            }
            const auto uniforms = Renderer::get_frame_allocator().allocate(&params, sizeof(params));
            binder.uniform_buffer("g_params", uniforms.buffer, uniforms.offset);
            for (const Bindings* bindings : {&reads, &writes})
            {
                for (const auto& [slot, texture] : *bindings)
                {
                    if (texture.is_valid())
                    {
                        binder.storage_texture(slot, resources.get(texture));
                    }
                }
            }
            cmd.dispatch((width + 7) / 8, (height + 7) / 8, 1);
        });
}

} // namespace

void add_reflection_pass(SceneView& view, BounceViewState& bounce, const RenderScene& rs, RGBuilder& builder,
                         const BouncePipelines& owned, const ScreenInputs& inputs, RGTextureHandle velocity,
                         RGTextureHandle depth_pyramid, RGTextureHandle colour, ScreenLightingHandles& screen,
                         const LightingHandles& lighting)
{
    const ScreenEffectSettings& effects   = rs.settings.get<ScreenEffectSettings>();
    ViewState&                  state     = view.state();
    const ReflectionPipelines   pipelines = owned.reflections;
    const uint32_t              width     = state.width;
    const uint32_t              height    = state.height;

    ReflectParams params{};
    params.inverse_view_projection   = inverse_view_projection_at_camera(rs.camera, state.jitter);
    const Math::Vec3f eye            = rs.camera.position;
    Math::Mat4f       from_camera    = Math::Mat4f::identity();
    from_camera.m[12]                = eye.x;
    from_camera.m[13]                = eye.y;
    from_camera.m[14]                = eye.z;
    params.view_projection           = offset_clip(rs.camera.view_projection, state.jitter) * from_camera;
    const ReprojectionConstants last = make_reprojection(state, rs.camera);
    params.reprojection              = last.reprojection;
    params.previous_depth_plane      = last.previous_depth_plane;
    const Math::Mat4f& v             = rs.camera.view;
    const bool         perspective   = rs.camera.projection.m[11] != 0.0f;
    params.camera_forward            = {v.m[2], v.m[6], v.m[10], perspective ? 0.0f : 1.0f};
    params.jitter_ndc[0]             = state.jitter.x;
    params.jitter_ndc[1]             = state.jitter.y;
    params.size[0]                   = width;
    params.size[1]                   = height;
    const ScreenGrid grid            = screen_grid(view, screen_sampling(view).reflection_scale);
    params.half_size[0]              = grid.size[0];
    params.half_size[1]              = grid.size[1];
    params.offset[0]                 = grid.offset[0];
    params.offset[1]                 = grid.offset[1];
    params.scale                     = grid.scale;
    params.iterations                = screen_sampling(view).iterations;
    params.reuse                     = view.screen_reuse ? 1 : 0;
    params.frame                     = state.noise_frame;
    params.intensity                 = Math::clamp(effects.ssr_intensity, 0.0f, 1.0f);
    params.max_roughness             = Math::clamp(effects.ssr_max_roughness, 0.05f, 1.0f);
    params.distance                  = Math::max(effects.ssr_distance, 0.1f);
    params.thickness                 = Math::max(effects.ssr_thickness, 0.01f);
    params.most                      = k_brightest / Math::exp2(state.develop.exposure);
    params.pixel_scale               = Math::abs(rs.camera.projection.m[5]) * 0.5f * static_cast<float>(height);

    const RGTextureDesc   half{params.half_size[0], params.half_size[1], GRIPixelFormat::RGBA16Float, 1, 1, true};
    const RGTextureHandle rays = builder.create_texture("reflect_rays", half);
    const RGTextureHandle hits = builder.create_texture("reflect_hits", half);
    const DenoisedSignals resolved{builder.create_texture("reflect_resolved", half),
                                   builder.create_texture("reflect_length", half)};
    const MediaInputs     media = read_media(builder, view, rs, lighting);
    add_reflect_pass(builder, "ReflectTrace", pipelines.trace, params,
                     {{{"g_depth", inputs.depth},
                       {"g_normal", inputs.normal},
                       {"g_pyramid", depth_pyramid},
                       {"g_colour", colour},
                       {"g_velocity", velocity}}},
                     {{{"g_ray", rays}, {"g_hit", hits}}}, params.half_size[0], params.half_size[1], media);
    add_reflect_pass(builder, "ReflectResolve", pipelines.resolve, params,
                     {{{"g_depth", inputs.depth}, {"g_normal", inputs.normal}, {"g_rays", rays}, {"g_hits", hits}}},
                     {{{"g_resolved", resolved.open}, {"g_length", resolved.bounce}}}, params.half_size[0],
                     params.half_size[1]);
    const DenoisedSignals filtered =
        view.screen_filter ? add_denoise_passes(view, rs, builder, owned, resolved, inputs, velocity,
                                                bounce.reflection_history, params.offset, DenoiseKind::Reflections)
                           : resolved;

    if (!screen.meta.is_valid())
    {
        screen.meta = filtered.meta;
    }

    screen.specular = builder.import_texture(
        "screen_specular", screen_target(bounce.screen_specular_rt, width, height, GRIPixelFormat::RGBA16Float));
    // The ambient pass writes the same depths when it runs, so one texture serves both.
    if (!screen.view_depth.is_valid())
    {
        screen.view_depth = builder.import_texture(
            "screen_view_depth", screen_target(bounce.screen_view_depth_rt, width, height, GRIPixelFormat::R32Float));
    }
    add_reflect_pass(builder, "ReflectUpsample", pipelines.upsample, params,
                     {{{"g_depth", inputs.depth}, {"g_normal", inputs.normal}, {"g_traced", filtered.open}}},
                     {{{"g_specular", screen.specular}, {"g_view_depth", screen.view_depth}}}, width, height);
}

} // namespace Ignis
