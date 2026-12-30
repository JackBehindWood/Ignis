#include "igpch.h"
#include "AmbientPass.h"
#include "Ignis/Rendering/Core/Renderer.h"
#include "Ignis/Rendering/Core/RenderSystem.h"
#include "Ignis/Rendering/Core/ShaderBinder.h"
#include "Ignis/Rendering/Passes/LitPass.h"
#include "Ignis/Rendering/Passes/DeferredLightingPass.h"
#include "Ignis/Rendering/Pipeline/RenderScene.h"
#include "Ignis/Rendering/Modules/Bounce/Denoiser.h"
#include "Ignis/Rendering/Modules/Bounce/Reprojection.h"
#include "Ignis/Rendering/Modules/Bounce/ScreenTargets.h"
#include "Ignis/Rendering/RenderGraph/RGBuilder.h"

#include "Ignis/Rendering/Modules/Bounce/BouncePipelines.h"

namespace Ignis
{

namespace
{

constexpr float k_brightest = 200.0f; // exposed, well past white; only fireflies reach it

struct AmbientParams
{
    Math::Mat4f inverse_view_projection;
    Math::Vec4f camera_right;
    Math::Vec4f camera_up;
    Math::Vec4f camera_forward;
    uint32_t    size[2];
    uint32_t    half_size[2];
    uint32_t    offset[2];
    uint32_t    frame;
    float       intensity;
    uint32_t    slices;
    uint32_t    steps;
    uint32_t    bounce;
    float       most;
    Math::Mat4f reprojection;
    Math::Vec4f previous_depth_plane;
    float       jitter_ndc[2];
    float       bounce_intensity;
    uint32_t    scale;
};

void bind_params(ShaderBinder& binder, const AmbientParams& params)
{
    const auto uniforms = Renderer::get_frame_allocator().allocate(&params, sizeof(params));
    binder.uniform_buffer("g_params", uniforms.buffer, uniforms.offset);
}

} // namespace

ScreenLightingHandles add_ambient_pass(SceneView& view, BounceViewState& bounce, const RenderScene& rs,
                                       RGBuilder& builder, const BouncePipelines& owned, const ScreenInputs& inputs,
                                       RGTextureHandle velocity, RGTextureHandle colour,
                                       const LightingHandles& lighting)
{
    const ScreenEffectSettings& effects  = rs.settings.get<ScreenEffectSettings>();
    ViewState&                  state    = view.state();
    const uint32_t              width    = state.width;
    const uint32_t              height   = state.height;
    const AmbientPipelines      pipeline = owned.ambient;

    AmbientParams params{};
    params.inverse_view_projection = inverse_view_projection_at_camera(rs.camera, state.jitter);
    const Math::Mat4f& v           = rs.camera.view;
    const bool         perspective = rs.camera.projection.m[11] != 0.0f;
    params.camera_right   = {v.m[0], v.m[4], v.m[8], Math::abs(rs.camera.projection.m[5]) * 0.5f * float(height)};
    params.camera_up      = {v.m[1], v.m[5], v.m[9], perspective ? 0.0f : 1.0f};
    params.camera_forward = {v.m[2], v.m[6], v.m[10],
                             Math::max(effects.gi ? effects.gi_distance : effects.ao_radius, 0.01f)};
    params.size[0]        = width;
    params.size[1]        = height;
    const ScreenGrid grid = screen_grid(view, screen_sampling(view).scale);
    params.half_size[0]   = grid.size[0];
    params.half_size[1]   = grid.size[1];
    params.offset[0]      = grid.offset[0];
    params.offset[1]      = grid.offset[1];
    params.scale          = grid.scale;
    params.frame          = state.noise_frame;
    // With bounced light, what a surface blocks of the sky is what it sends back, so it all has to be blocked.
    params.intensity                 = effects.ambient_occlusion ? Math::clamp(effects.ao_intensity, 0.0f, 1.0f) : 1.0f;
    params.bounce                    = effects.gi ? 1 : 0;
    params.most                      = k_brightest / Math::exp2(state.develop.exposure);
    params.bounce_intensity          = Math::clamp(effects.gi_intensity, 0.0f, 1.0f);
    const ReprojectionConstants last = make_reprojection(state, rs.camera);
    params.reprojection              = last.reprojection;
    params.previous_depth_plane      = last.previous_depth_plane;
    params.jitter_ndc[0]             = state.jitter.x;
    params.jitter_ndc[1]             = state.jitter.y;
    const ScreenSampling sampling    = screen_sampling(view);
    params.slices                    = sampling.slices;
    params.steps                     = effects.gi ? sampling.gi_steps : sampling.steps;

    const RGTextureDesc   march_desc{params.half_size[0], params.half_size[1], GRIPixelFormat::RGBA16Float, 1, 1, true};
    const DenoisedSignals march{builder.create_texture("ambient_march", march_desc),
                                builder.create_texture("ambient_bounce", march_desc)};

    ScreenLightingHandles out;
    out.indirect = builder.import_texture(
        "screen_indirect", screen_target(bounce.screen_indirect_rt, width, height, GRIPixelFormat::RGBA16Float));
    out.bent = builder.import_texture(
        "screen_bent", screen_target(bounce.screen_bent_rt, width, height, GRIPixelFormat::RGB10A2Unorm));
    out.view_depth = builder.import_texture(
        "screen_view_depth", screen_target(bounce.screen_view_depth_rt, width, height, GRIPixelFormat::R32Float));

    // Without bounce light there is no last frame to read, so any texture fills the slot.
    const RGTextureHandle lit = colour.is_valid() ? colour : inputs.normal;
    for (const RGTextureHandle texture : {inputs.depth, inputs.normal, velocity, lit})
    {
        builder.read_storage_texture(texture);
    }
    builder.write_storage_texture(march.open);
    builder.write_storage_texture(march.bounce);
    const MediaInputs media = read_media(builder, view, rs, lighting);
    builder.add_compute_pass("AmbientMarch",
                             [params, inputs, velocity, lit, march, media,
                              march_with = pipeline.march](const RGResources& resources, GRICommandList& cmd)
                             {
                                 if (!march_with)
                                 {
                                     return;
                                 }
                                 ShaderBinder binder(cmd, *march_with);
                                 bind_media(binder, resources, media);
                                 bind_params(binder, params);
                                 binder.storage_texture("g_depth", resources.get(inputs.depth));
                                 binder.storage_texture("g_normal", resources.get(inputs.normal));
                                 binder.storage_texture("g_velocity", resources.get(velocity));
                                 binder.storage_texture("g_colour", resources.get(lit));
                                 binder.storage_texture("g_march", resources.get(march.open));
                                 binder.storage_texture("g_march_bounce", resources.get(march.bounce));
                                 cmd.dispatch((params.half_size[0] + 7) / 8, (params.half_size[1] + 7) / 8, 1);
                             });

    const DenoisedSignals filtered =
        view.screen_filter ? add_denoise_passes(view, rs, builder, owned, march, inputs, velocity,
                                                bounce.ambient_history, params.offset, DenoiseKind::Ambient)
                           : march;

    out.meta = filtered.meta;

    for (const RGTextureHandle texture : {inputs.depth, inputs.normal, filtered.open, filtered.bounce})
    {
        builder.read_storage_texture(texture);
    }
    builder.write_storage_texture(out.indirect);
    builder.write_storage_texture(out.bent);
    builder.write_storage_texture(out.view_depth);
    builder.add_compute_pass(
        "AmbientUpsample",
        [params, inputs, filtered, out, upsample = pipeline.upsample](const RGResources& resources, GRICommandList& cmd)
        {
            if (!upsample)
            {
                return;
            }
            ShaderBinder binder(cmd, *upsample);
            bind_params(binder, params);
            binder.storage_texture("g_depth", resources.get(inputs.depth));
            binder.storage_texture("g_normal", resources.get(inputs.normal));
            binder.storage_texture("g_traced", resources.get(filtered.open));
            binder.storage_texture("g_traced_bounce", resources.get(filtered.bounce));
            binder.storage_texture("g_indirect", resources.get(out.indirect));
            binder.storage_texture("g_bent", resources.get(out.bent));
            binder.storage_texture("g_view_depth", resources.get(out.view_depth));
            cmd.dispatch((params.size[0] + 7) / 8, (params.size[1] + 7) / 8, 1);
        });
    return out;
}

} // namespace Ignis
