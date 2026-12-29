#include "igpch.h"
#include "ContactShadowPass.h"
#include "Ignis/Rendering/Passes/DeferredLightingPass.h"
#include "Ignis/Rendering/Pipeline/Jitter.h"
#include "Ignis/Rendering/Pipeline/RenderScene.h"
#include "Ignis/Rendering/Pipeline/SceneView.h"
#include "Ignis/Rendering/Core/Renderer.h"
#include "Ignis/Rendering/Core/ShaderBinder.h"
#include "Ignis/Rendering/RenderGraph/RGBuilder.h"

namespace Ignis
{

namespace
{

struct ContactParams
{
    Math::Mat4f view_projection;
    Math::Mat4f inverse_view_projection;
    Math::Vec4f camera_forward;
    Math::Vec4f sun;
    uint32_t    size[2];
    uint32_t    steps;
    uint32_t    frame;
};

} // namespace

RGTextureHandle add_contact_shadow_pass(SceneView& view, const RenderScene& rs, RGBuilder& builder,
                                        RGTextureHandle depth)
{
    const ViewState& state = view.state();

    ContactParams params{};
    Math::Mat4f   rotation = rs.camera.view;
    rotation.m[12]         = 0.0f;
    rotation.m[13]         = 0.0f;
    rotation.m[14]         = 0.0f;

    params.view_projection         = offset_clip(rs.camera.projection * rotation, state.jitter);
    params.inverse_view_projection = inverse_view_projection_at_camera(rs.camera, state.jitter);
    const Math::Mat4f& v           = rs.camera.view;
    const bool         perspective = rs.camera.projection.m[11] != 0.0f;
    params.camera_forward          = {v.m[2], v.m[6], v.m[10], perspective ? 0.0f : 1.0f};
    for (const GPULightData& light : rs.lights)
    {
        if (light.type == LightType::Directional && light.shadow_index >= 0)
        {
            const Math::Vec3f toward = (light.direction * -1.0f).normalized();
            params.sun               = {toward.x, toward.y, toward.z, rs.contact_length};
            break;
        }
    }
    params.size[0] = state.width;
    params.size[1] = state.height;
    params.steps   = view.shadow_quality == ShadowQuality::Ultra ? 24 : 12;
    // Restarts with the accumulation, which averages the noise out.
    params.frame = state.temporal ? state.jitter_frame : 0;

    const RGTextureHandle out =
        builder.create_texture("contact_shadow", {state.width, state.height, GRIPixelFormat::RG16Float, 1, 1, true});
    builder.read_storage_texture(depth);
    builder.write_storage_texture(out);
    builder.add_compute_pass("ContactShadows",
                             [params, depth, out](const RGResources& resources, GRICommandList& cmd)
                             {
                                 const auto pipeline = Renderer::get_global_cache().get_contact_pipeline();
                                 if (!pipeline)
                                 {
                                     return;
                                 }
                                 ShaderBinder binder(cmd, *pipeline);
                                 const auto   uniforms =
                                     Renderer::get_frame_allocator().allocate(&params, sizeof(params));
                                 binder.uniform_buffer("g_params", uniforms.buffer, uniforms.offset);
                                 binder.storage_texture("g_depth", resources.get(depth));
                                 binder.storage_texture("g_contact", resources.get(out));
                                 cmd.dispatch((params.size[0] + 7) / 8, (params.size[1] + 7) / 8, 1);
                             });
    return out;
}

} // namespace Ignis
