#include "igpch.h"
#include "AmbientPass.h"
#include "Ignis/Rendering/Core/Renderer.h"
#include "Ignis/Rendering/Core/RenderSystem.h"
#include "Ignis/Rendering/Core/ShaderBinder.h"
#include "Ignis/Rendering/Passes/DeferredLightingPass.h"
#include "Ignis/Rendering/Pipeline/RenderScene.h"
#include "Ignis/Rendering/ScreenSpace/Denoiser.h"
#include "Ignis/Rendering/RenderGraph/RGBuilder.h"

namespace Ignis
{

namespace
{

constexpr uint32_t k_slices = 2;
constexpr uint32_t k_steps  = 8;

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
    uint32_t    _pad[2];
};

GRITexture2D* screen_target(GRITexture2DPtr& texture, uint32_t width, uint32_t height, GRIPixelFormat format)
{
    if (!texture)
    {
        GRITexture2DDesc desc;
        desc.width                  = width;
        desc.height                 = height;
        desc.format                 = format;
        desc.allow_unordered_access = true;
        texture                     = RenderSystem::get_gri()->create_texture2d(desc);
    }
    return texture.get();
}

void bind_params(ShaderBinder& binder, const AmbientParams& params)
{
    const auto uniforms = Renderer::get_frame_allocator().allocate(&params, sizeof(params));
    binder.uniform_buffer("g_params", uniforms.buffer, uniforms.offset);
}

} // namespace

ScreenLightingHandles add_ambient_pass(SceneView& view, const RenderScene& rs, RGBuilder& builder,
                                       const ScreenInputs& inputs, RGTextureHandle velocity)
{
    ViewState&             state    = view.state();
    const uint32_t         width    = state.width;
    const uint32_t         height   = state.height;
    const AmbientPipelines pipeline = Renderer::get_global_cache().get_ambient_pipelines();

    AmbientParams params{};
    params.inverse_view_projection = inverse_view_projection_at_camera(rs.camera, state.jitter);
    const Math::Mat4f& v           = rs.camera.view;
    const bool         perspective = rs.camera.projection.m[11] != 0.0f;
    params.camera_right   = {v.m[0], v.m[4], v.m[8], std::abs(rs.camera.projection.m[5]) * 0.5f * float(height)};
    params.camera_up      = {v.m[1], v.m[5], v.m[9], perspective ? 0.0f : 1.0f};
    params.camera_forward = {v.m[2], v.m[6], v.m[10], Math::max(rs.screen.ao_radius, 0.01f)};
    params.size[0]        = width;
    params.size[1]        = height;
    params.half_size[0]   = (width + 1) / 2;
    params.half_size[1]   = (height + 1) / 2;
    // Each of a half pixel's four in turn, diagonals first.
    constexpr uint32_t k_offsets[4][2] = {{0, 0}, {1, 1}, {1, 0}, {0, 1}};
    params.offset[0]                   = k_offsets[state.noise_frame % 4][0];
    params.offset[1]                   = k_offsets[state.noise_frame % 4][1];
    params.frame                       = state.noise_frame;
    params.intensity                   = Math::clamp(rs.screen.ao_intensity, 0.0f, 1.0f);
    params.slices                      = view.screen_slices ? view.screen_slices : k_slices;
    params.steps                       = view.screen_steps ? view.screen_steps : k_steps;

    const RGTextureDesc   march_desc{params.half_size[0], params.half_size[1], GRIPixelFormat::RGBA16Float, 1, 1, true};
    const RGTextureHandle march = builder.create_texture("ambient_march", march_desc);

    ScreenLightingHandles out;
    out.indirect = builder.import_texture(
        "screen_indirect", screen_target(state.screen_indirect_rt, width, height, GRIPixelFormat::RGBA16Float));
    out.bent = builder.import_texture("screen_bent",
                                      screen_target(state.screen_bent_rt, width, height, GRIPixelFormat::RGB10A2Unorm));
    out.view_depth = builder.import_texture(
        "screen_view_depth", screen_target(state.screen_view_depth_rt, width, height, GRIPixelFormat::R32Float));

    builder.read_storage_texture(inputs.depth);
    builder.read_storage_texture(inputs.normal);
    builder.write_storage_texture(march);
    builder.add_compute_pass(
        "AmbientMarch",
        [params, inputs, march, march_with = pipeline.march](const RGResources& resources, GRICommandList& cmd)
        {
            if (!march_with)
            {
                return;
            }
            ShaderBinder binder(cmd, *march_with);
            bind_params(binder, params);
            binder.storage_texture("g_depth", resources.get(inputs.depth));
            binder.storage_texture("g_normal", resources.get(inputs.normal));
            binder.storage_texture("g_march", resources.get(march));
            cmd.dispatch((params.half_size[0] + 7) / 8, (params.half_size[1] + 7) / 8, 1);
        });

    const RGTextureHandle filtered = view.screen_filter ? add_denoise_passes(view, rs, builder, march, inputs, velocity,
                                                                             state.ambient_history, params.offset)
                                                        : march;

    builder.read_storage_texture(inputs.depth);
    builder.read_storage_texture(inputs.normal);
    builder.read_storage_texture(filtered);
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
            binder.storage_texture("g_traced", resources.get(filtered));
            binder.storage_texture("g_indirect", resources.get(out.indirect));
            binder.storage_texture("g_bent", resources.get(out.bent));
            binder.storage_texture("g_view_depth", resources.get(out.view_depth));
            cmd.dispatch((params.size[0] + 7) / 8, (params.size[1] + 7) / 8, 1);
        });
    return out;
}

} // namespace Ignis
