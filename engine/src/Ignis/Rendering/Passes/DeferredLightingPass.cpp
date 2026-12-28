#include "igpch.h"
#include "DeferredLightingPass.h"
#include "Ignis/Math/Projection.h"
#include "Ignis/Rendering/Pipeline/Jitter.h"
#include "Ignis/Rendering/Core/Renderer.h"
#include "Ignis/Rendering/Core/ShaderBinder.h"
#include "Ignis/Rendering/RenderGraph/RGBuilder.h"

namespace Ignis
{

namespace
{

struct DeferredParams
{
    Math::Mat4f inverse_view_projection;
    float       inverse_size[2];
    float       _pad[2];
};

} // namespace

Math::Mat4f inverse_view_projection_at_camera(const CameraData& camera, const Math::Vec2f& jitter)
{
    Math::Mat4f rotation          = camera.view;
    rotation.m[12]                = 0.0f;
    rotation.m[13]                = 0.0f;
    rotation.m[14]                = 0.0f;
    const bool        perspective = camera.projection.m[11] != 0.0f;
    const Math::Mat4f inverse = rotation.transposed() * (perspective ? Math::inverse_perspective_mat(camera.projection)
                                                                     : Math::inverse_ortho_lh_mat(camera.projection));
    return inverse * offset_clip(Math::Mat4f::identity(), {-jitter.x, -jitter.y});
}

void add_deferred_lighting_pass(SceneView& view, const RenderScene& rs, RGBuilder& builder, RGTextureHandle color,
                                RGTextureHandle depth, const GBufferHandles& gbuffer, const LightingHandles& lighting)
{
    ViewState& state = view.state();
    for (const RGTextureHandle texture : {gbuffer.albedo_metallic, gbuffer.normal_roughness, gbuffer.occlusion, depth})
    {
        builder.read_texture(texture);
    }
    read_lighting(builder, lighting);
    builder.write_render_target(0, color, {GRILoadAction::Load, GRIStoreAction::Store, {}});

    const DeferredParams params{inverse_view_projection_at_camera(rs.camera, state.jitter),
                                {1.0f / static_cast<float>(state.width), 1.0f / static_cast<float>(state.height)},
                                {}};
    builder.add_pass("DeferredLighting", RGPassType::Graphics,
                     [&view, params, depth, gbuffer, lighting, environment = scene_environment(view, rs, lighting)](
                         const RGResources& resources, GRICommandList& cmd)
                     {
                         const SharedPtr<Material> material =
                             Renderer::get_global_cache().get_deferred_lighting_material();
                         if (!material)
                         {
                             return;
                         }
                         ShaderBinder binder(cmd, *material->get_pipeline_entry());
                         bind_lighting(binder, view, resources, lighting, environment);
                         const auto uniforms = Renderer::get_frame_allocator().allocate(&params, sizeof(params));
                         binder.uniform_buffer("g_deferred", uniforms.buffer, uniforms.offset);
                         binder.texture("g_gbuffer0", resources.get(gbuffer.albedo_metallic));
                         binder.texture("g_gbuffer1", resources.get(gbuffer.normal_roughness));
                         binder.texture("g_gbuffer2", resources.get(gbuffer.occlusion));
                         binder.texture("g_scene_depth", resources.get(depth));
                         cmd.draw_primitives(3);
                     });
}

} // namespace Ignis
