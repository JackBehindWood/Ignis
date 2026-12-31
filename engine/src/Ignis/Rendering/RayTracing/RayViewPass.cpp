#include "igpch.h"
#include "RayViewPass.h"
#include "RayTracePass.h"
#include "Ignis/Rendering/Core/Renderer.h"
#include "Ignis/Rendering/Core/ShaderBinder.h"
#include "Ignis/Rendering/GRI/GRICommandList.h"
#include "Ignis/Rendering/Modules/Contexts.h"
#include "Ignis/Rendering/Passes/DeferredLightingPass.h"
#include "Ignis/Rendering/Pipeline/RenderScene.h"
#include "Ignis/Rendering/Pipeline/SceneView.h"

namespace Ignis
{

bool RayViewPass::add_primary_rays(SceneView& view, const RenderScene& rs, RGBuilder& builder, PrimaryRays& out)
{
    if (!m_rays)
    {
        const PipelineContext context{Renderer::get_config().engine_shaders, 1};
        m_rays = context.compute("raytracing/ray_view.hlsl", "CSRays");
        m_show = context.compute("raytracing/ray_view.hlsl", "CSShow");
    }
    GRIAccelerationStructure* scene = Renderer::get_ray_scene().update(rs);
    if (!scene || !m_rays || !m_show)
    {
        return false;
    }
    const ViewState& state             = view.state();
    out.params.inverse_view_projection = inverse_view_projection_at_camera(rs.camera, {});
    out.params.camera                  = rs.camera.position;
    out.params.width                   = state.width;
    out.params.height                  = state.height;

    const uint32_t count = state.width * state.height;
    out.rays = builder.create_buffer("primary_rays",
                                     {count * static_cast<uint32_t>(sizeof(GRIRay)), GRIBufferUsage::StorageBuffer});
    out.hits = builder.create_buffer("primary_hits",
                                     {count * static_cast<uint32_t>(sizeof(GRIRayHit)), GRIBufferUsage::StorageBuffer});
    builder.write_storage_buffer(out.rays);
    builder.add_compute_pass(
        "PrimaryRays",
        [pipeline = m_rays, params = out.params, rays = out.rays](const RGResources& resources, GRICommandList& cmd)
        {
            ShaderBinder binder(cmd, *pipeline);
            bind_uniform(binder, "g_params", &params, sizeof(params));
            binder.storage_buffer("g_rays", resources.get(rays));
            cmd.dispatch((params.width + 7) / 8, (params.height + 7) / 8, 1);
        });
    add_ray_trace_pass(builder, "PrimaryTrace", scene, out.rays, out.hits, count);
    return true;
}

RGTextureHandle RayViewPass::add(SceneView& view, const RenderScene& rs, RGBuilder& builder)
{
    PrimaryRays primary;
    if (!add_primary_rays(view, rs, builder, primary))
    {
        return {};
    }
    const RGTextureHandle picture = builder.create_texture(
        "ray_view", {primary.params.width, primary.params.height, GRIPixelFormat::RGBA16Float, 1, 1, true});
    builder.read_storage_buffer(primary.hits);
    builder.write_storage_texture(picture);
    builder.add_compute_pass("RayViewShow",
                             [pipeline = m_show, params = primary.params, hits = primary.hits,
                              picture](const RGResources& resources, GRICommandList& cmd)
                             {
                                 ShaderBinder binder(cmd, *pipeline);
                                 bind_uniform(binder, "g_params", &params, sizeof(params));
                                 binder.storage_buffer("g_hits", resources.get(hits));
                                 binder.storage_texture("g_out", resources.get(picture));
                                 cmd.dispatch((params.width + 7) / 8, (params.height + 7) / 8, 1);
                             });
    return picture;
}

} // namespace Ignis
