#include "igpch.h"
#include "SceneRenderer.h"
#include "Ignis/Rendering/Core/Renderer.h"
#include "Ignis/Rendering/Core/ShaderBinder.h"
#include "Ignis/Rendering/Core/RenderSystem.h"
#include "Ignis/Rendering/Passes/CullPass.h"
#include "Ignis/Rendering/Passes/DepthPrePass.h"
#include "Ignis/Rendering/Passes/LightClusterPass.h"
#include "Ignis/Rendering/Passes/MotionPass.h"
#include "Ignis/Rendering/Passes/TemporalPass.h"
#include "Ignis/Rendering/Pipeline/ViewPreparation.h"
#include "Ignis/Rendering/RenderGraph/RGBuilder.h"

namespace Ignis
{

SceneRenderHandles SceneRenderer::render_scene(SceneView& view, const RenderScene& rs, RGBuilder& builder)
{
    prepare_view(view, rs);
    ViewState&     state        = view.state();
    const uint32_t entity_count = static_cast<uint32_t>(rs.instance_data.size());

    RGTextureHandle color = builder.import_texture("scene_color", state.color_rt.get());
    RGTextureHandle depth = builder.import_texture("scene_depth", state.depth_rt.get());

    const bool has_draws = (!state.depth_batches.empty() || !state.fwd_batches.empty()) &&
                           state.frame_buffers().entity_data && state.frame_buffers().draw_args &&
                           state.frame_buffers().visible_indices;

    constexpr GRIBufferUsage k_storage_dynamic = static_cast<GRIBufferUsage>(
        static_cast<uint32_t>(GRIBufferUsage::StorageBuffer) | static_cast<uint32_t>(GRIBufferUsage::Dynamic));
    constexpr GRIBufferUsage k_indirect_dynamic = static_cast<GRIBufferUsage>(
        static_cast<uint32_t>(GRIBufferUsage::StorageBuffer) | static_cast<uint32_t>(GRIBufferUsage::IndirectBuffer) |
        static_cast<uint32_t>(GRIBufferUsage::Dynamic));

    RGBufferHandle vis_h =
        has_draws ? builder.import_buffer("vis_indices", state.frame_buffers().visible_indices.get(), k_storage_dynamic)
                  : RGBufferHandle{};
    RGBufferHandle draw_args_h =
        has_draws ? builder.import_buffer("draw_args", state.frame_buffers().draw_args.get(), k_indirect_dynamic)
                  : RGBufferHandle{};

    PipelineInputs inputs;
    inputs.color             = color;
    inputs.depth             = depth;
    inputs.draws             = {vis_h, draw_args_h};
    inputs.gpu_visible       = add_cull_pass(view, builder, entity_count);
    inputs.lighting.shadows  = add_shadow_passes(view, builder, inputs.draws);
    inputs.lighting.clusters = add_light_cluster_pass(view, builder);
    if (rs.atmosphere)
    {
        inputs.lighting.atmosphere = add_atmosphere_passes(
            builder, state.atmosphere, Renderer::get_global_cache().get_atmosphere_pipelines(), *rs.atmosphere);
    }
    else
    {
        state.atmosphere.invalidate_light();
    }
    if (Renderer::get_config().shading_path == ShadingPath::Deferred)
    {
        m_deferred.add_passes(view, rs, builder, inputs);
    }
    else
    {
        m_forward.add_passes(view, rs, builder, inputs);
    }
    if (state.temporal)
    {
        RGTextureHandle flat_color = color;
        RGTextureHandle flat_depth = depth;
        if (state.samples > 1)
        {
            flat_depth = add_depth_resolve(view, builder, depth);
            flat_color = add_colour_resolve(view, rs, builder, color);
        }
        const MotionHandles   motion = add_motion_pass(view, builder, flat_depth);
        const RGTextureHandle output = add_temporal_pass(view, rs, builder, flat_color, flat_depth, motion);

        state.previous_view_projection = rs.camera.view_projection;
        const Math::Mat4f& v           = rs.camera.view;
        state.previous_depth_plane     = {v.m[2], v.m[6], v.m[10], v.m[14]};
        return {output, flat_depth, inputs.draws, inputs.gpu_visible};
    }

    return {color, depth};
}

SceneRenderHandles SceneRenderer::render_tonemap(SceneView& view, const SceneRenderHandles& scene, RGBuilder& builder)
{
    ViewState&               state       = view.state();
    const GlobalEngineCache& gec         = Renderer::get_global_cache();
    const bool               passthrough = view.debug_mode != 0;
    // An accumulated frame has one sample, and its depth is already single sampled.
    const bool          resolved    = state.temporal || !state.resolved_depth_rt;
    SharedPtr<Material> tonemap_mat = state.temporal ? gec.get_temporal_tonemap_material(passthrough)
                                      : passthrough  ? gec.get_passthrough_material()
                                                     : gec.get_tonemap_material();
    RGTextureHandle     ldr         = builder.import_texture("scene_ldr", state.ldr_rt.get());
    RGTextureHandle     depth       = scene.depth;
    builder.read_texture(scene.color);
    if (!resolved)
    {
        builder.read_texture(scene.depth);
        depth = builder.import_texture("scene_depth_resolved", state.resolved_depth_rt.get());
        builder.write_depth_stencil(depth, {GRILoadAction::DontCare, GRIStoreAction::Store, k_far_depth});
    }
    builder.write_render_target(0, ldr, RGColorAttachmentDesc::clear({0.0f, 0.0f, 0.0f, 1.0f}));
    builder.add_pass("Tonemap", RGPassType::Graphics,
                     [&state, tonemap_mat, scene, resolved, sharpness = view.sharpness](const RGResources& resources,
                                                                                        GRICommandList&    cmd)
                     {
                         if (!tonemap_mat)
                         {
                             return;
                         }
                         ShaderBinder binder(cmd, *tonemap_mat->get_pipeline_entry());
                         const float  params[4] = {state.exposure, sharpness, 0.0f, 0.0f};
                         const auto   uniforms  = Renderer::get_frame_allocator().allocate(params, sizeof(params));
                         binder.uniform_buffer("g_params", uniforms.buffer, uniforms.offset);
                         binder.texture("g_hdr", resources.get(scene.color));
                         if (!resolved)
                         {
                             binder.texture("g_depth", resources.get(scene.depth));
                         }
                         cmd.draw_primitives(3);
                     });
    return {ldr, depth};
}

RGTextureHandle SceneRenderer::render_overlay_depth(SceneView& view, const SceneRenderHandles& scene,
                                                    RGBuilder& builder)
{
    ViewState& state = view.state();
    if (!state.temporal)
    {
        return {};
    }
    if (!state.overlay_depth_rt)
    {
        GRITexture2DDesc desc;
        desc.width             = state.width;
        desc.height            = state.height;
        desc.num_mip_levels    = 1;
        desc.format            = GRIPixelFormat::Depth32Float;
        state.overlay_depth_rt = RenderSystem::get_gri()->create_texture2d(desc);
    }
    const RGTextureHandle flat   = builder.import_texture("overlay_depth", state.overlay_depth_rt.get());
    RGTextureHandle       target = flat;
    if (state.samples > 1)
    {
        const RGTextureDesc desc{state.width, state.height, GRIPixelFormat::Depth32Float, 1, state.samples};
        target = builder.create_texture("overlay_depth_samples", desc);
    }
    add_depth_prepass(view, builder, target, scene.draws, scene.gpu_visible, state.overlay_frame);
    if (state.samples > 1)
    {
        add_farthest_depth_resolve(builder, target, flat);
    }
    return flat;
}

} // namespace Ignis
