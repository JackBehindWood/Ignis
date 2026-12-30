#include "igpch.h"
#include "SceneRenderer.h"
#include "Ignis/Rendering/Core/Renderer.h"
#include "Ignis/Rendering/Core/ShaderBinder.h"
#include "Ignis/Rendering/Core/RenderSystem.h"
#include "Ignis/Rendering/Passes/FogPass.h"
#include "Ignis/Rendering/Modules/Contexts.h"
#include "Ignis/Rendering/Passes/CullPass.h"
#include "Ignis/Rendering/Passes/DepthPrePass.h"
#include "Ignis/Rendering/Passes/LightClusterPass.h"
#include "Ignis/Rendering/Passes/MotionPass.h"
#include "Ignis/Rendering/Passes/TemporalPass.h"
#include "Ignis/Rendering/PostProcess/PostPasses.h"
#include "Ignis/Rendering/ScreenSpace/AmbientPass.h"
#include "Ignis/Rendering/ScreenSpace/Pyramids.h"
#include "Ignis/Rendering/ScreenSpace/ReflectionPass.h"
#include "Ignis/Rendering/ScreenSpace/ScreenDebug.h"
#include "Ignis/Rendering/ScreenSpace/ScreenInputs.h"
#include "Ignis/Rendering/Pipeline/ViewPreparation.h"
#include "Ignis/Rendering/RenderGraph/RGBuilder.h"

namespace Ignis
{

namespace
{

template <typename Fn>
void for_each_module(Fn&& fn)
{
    const ModuleRegistry& modules = Renderer::get_modules();
    for (const RenderModuleId id : modules.order())
    {
        if (modules.is_enabled(id))
        {
            fn(modules.get(id));
        }
    }
}

void record_modules(RecordPoint point, RecordContext& context)
{
    for_each_module([&](RenderModule& module) { module.record(point, context); });
}

} // namespace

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

    RGBlackboard& blackboard = state.blackboard;
    blackboard.clear();
    SurfaceImages& images = blackboard.add<SurfaceImages>();
    images.color          = color;
    ViewRequest request{view, rs};
    for_each_module([&](RenderModule& module) { module.configure(request); });
    RecordContext context{view, rs, builder, blackboard};

    PipelineInputs inputs;
    inputs.color                    = color;
    inputs.depth                    = depth;
    inputs.draws                    = {vis_h, draw_args_h};
    inputs.gpu_visible              = add_cull_pass(view, builder, entity_count);
    inputs.lighting.shadows         = add_shadow_passes(view, builder, inputs.draws);
    blackboard.add<ShadowAtlases>() = inputs.lighting.shadows;
    inputs.lighting.clusters        = add_light_cluster_pass(view, builder);
    if (rs.atmosphere)
    {
        inputs.lighting.atmosphere = add_atmosphere_passes(
            builder, state.atmosphere, Renderer::get_global_cache().get_atmosphere_pipelines(), *rs.atmosphere,
            rs.sky_camera, state.atmosphere.aerial_range * rs.aerial_scale * 0.001f);
    }
    else
    {
        state.atmosphere.invalidate_light();
    }
    if (state.fog.volume.x > 0.0f && (view.scene_debug_mode() == 0 || view.scene_debug_mode() == k_fog_debug_mode))
    {
        inputs.lighting.fog = add_fog_passes(view, rs, builder, inputs.lighting);
    }
    const bool            deferred = Renderer::get_config().shading_path == ShadingPath::Deferred;
    const GeometryHandles geometry =
        deferred ? m_deferred.add_geometry(view, builder, inputs) : m_forward.add_geometry(view, builder, inputs);
    // Screen space effects read the surfaces, and where they were, before anything is lit.
    ScreenInputs            screen;
    MotionHandles           motion;
    RGHistoryTextureHandles lit;
    if (state.temporal || state.screen)
    {
        // Written by the temporal pass, or by a copy of the lit frame when there is none.
        const RGTextureDesc desc{state.width, state.height, GRIPixelFormat::RGBA16Float, 1, 1, true};
        lit = builder.import_history("taa_color", state.color_history, desc);
    }
    if (state.screen)
    {
        screen = add_screen_inputs(view, builder, depth, geometry.normal);
        motion = add_motion_pass(view, builder, screen.depth);
        // Only reflections march the depth pyramid, and only they and bounce light read the last lit frame.
        const RGTextureHandle closest =
            rs.screen.reflections ? add_depth_pyramid(view, builder, screen.depth) : RGTextureHandle{};
        RGTextureHandle colour;
        if (rs.screen.reads_lit_colour())
        {
            // Read before this frame's lit colour replaces the pre-exposure it was stored at.
            const float scale = lit.previous_valid ? state.pre_exposure / state.history_pre_exposure : 0.0f;
            colour            = add_colour_pyramid(view, builder, lit.previous, scale);
        }
        if (rs.screen.ambient_occlusion || rs.screen.gi)
        {
            inputs.lighting.screen =
                add_ambient_pass(view, rs, builder, screen, motion.velocity, colour, inputs.lighting);
        }
        if (rs.screen.reflections)
        {
            add_reflection_pass(view, rs, builder, screen, motion.velocity, closest, colour, inputs.lighting.screen,
                                inputs.lighting);
        }
    }
    // Single sampled, for what reads depth as one value a pixel; made when first needed.
    RGTextureHandle flat_depth = state.screen ? screen.depth : state.samples == 1 ? depth : RGTextureHandle{};
    if (request.flat_depth)
    {
        if (!flat_depth.is_valid())
        {
            flat_depth = add_depth_resolve(view, builder, depth);
        }
        images.flat_depth = flat_depth;
    }
    record_modules(RecordPoint::AfterGeometry, context);
    if (const auto* shadow = blackboard.find<Published<ShadowRole>>())
    {
        inputs.lighting.shadow = shadow->bindings;
    }
    if (deferred)
    {
        m_deferred.add_lighting(view, rs, builder, inputs, geometry);
    }
    else
    {
        m_forward.add_lighting(view, rs, builder, inputs, geometry);
    }

    // Debug views hold display colours, which must not be read back as light.
    if (state.screen && rs.screen.reads_lit_colour() && !state.temporal && view.scene_debug_mode() == 0)
    {
        const RGTextureHandle flat =
            state.samples > 1 ? add_colour_resolve(view, std::exp2(state.post.exposure), builder, color) : color;
        add_colour_history(view, builder, flat, lit.current);
    }

    SceneRenderHandles handles{color, depth};
    if (state.temporal)
    {
        RGTextureHandle flat_color = color;
        if (state.samples > 1)
        {
            if (!flat_depth.is_valid())
            {
                flat_depth = add_depth_resolve(view, builder, depth);
            }
            flat_color = add_colour_resolve(view, std::exp2(state.post.exposure), builder, color);
        }
        if (!state.screen)
        {
            motion = add_motion_pass(view, builder, flat_depth);
        }
        const RGTextureHandle output = add_temporal_pass(view, rs, builder, flat_color, flat_depth, motion, lit);
        handles                      = {output, flat_depth, inputs.draws, inputs.gpu_visible};
    }
    if (view.screen_debug_mode() != 0 && state.screen)
    {
        handles.color = add_screen_debug_pass(view, builder, screen, inputs.lighting.screen);
    }
    images.color = handles.color;
    record_modules(RecordPoint::Debug, context);
    handles.color = images.color;
    if (state.temporal || state.screen)
    {
        state.previous_view_projection = rs.camera.view_projection;
        const Math::Mat4f& v           = rs.camera.view;
        state.previous_depth_plane     = {v.m[2], v.m[6], v.m[10], v.m[14]};
    }
    return handles;
}

SceneRenderHandles SceneRenderer::render_post(SceneView& view, const SceneRenderHandles& scene, RGBuilder& builder)
{
    ViewState&      state = view.state();
    RGTextureHandle color = scene.color;
    RGTextureHandle depth = scene.depth;
    // An accumulated frame is already single sampled. Any other is resolved here, before it is developed.
    // A screen debug view's colours are single sampled already.
    const bool debug_colours = (view.screen_debug_mode() != 0 && state.screen) || view.debug_mode == k_atlas_debug_mode;
    if (!state.temporal && state.samples > 1)
    {
        depth = builder.import_texture("scene_depth_resolved", state.resolved_depth_rt.get());
        add_farthest_depth_resolve(builder, scene.depth, depth);
        // Debug views hold display colours, which average evenly.
        const float exposure = view.replaces_image() ? 0.0f : std::exp2(state.post.exposure);
        if (!debug_colours)
        {
            color = add_colour_resolve(view, exposure, builder, scene.color);
        }
    }
    const RGTextureHandle ldr = builder.import_texture("scene_ldr", state.ldr_rt.get());
    add_post_passes(view, state.post, builder, color, ldr);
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
