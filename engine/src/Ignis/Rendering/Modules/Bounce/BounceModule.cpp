#include "igpch.h"
#include "BounceModule.h"
#include "Ignis/Rendering/Modules/Contexts.h"
#include "Ignis/Rendering/Passes/LitPass.h"
#include "Ignis/Rendering/Passes/MotionPass.h"
#include "Ignis/Rendering/Pipeline/RenderScene.h"
#include "Ignis/Rendering/Pipeline/SceneView.h"
#include "Ignis/Rendering/RenderGraph/RGBlackboard.h"
#include "Ignis/Rendering/RenderGraph/RGBuilder.h"
#include "Ignis/Rendering/Modules/Bounce/AmbientPass.h"
#include "Ignis/Rendering/Modules/Bounce/Pyramids.h"
#include "Ignis/Rendering/Modules/Bounce/ReflectionPass.h"
#include "Ignis/Rendering/Modules/Bounce/ScreenDebug.h"

namespace Ignis
{

void BounceModule::create_pipelines(PipelineContext& context)
{
    m_pipelines.pyramids    = {context.compute("modules/bounce/pyramid.hlsl", "CSDepthBase"),
                               context.compute("modules/bounce/pyramid.hlsl", "CSDepthDown"),
                               context.compute("modules/bounce/pyramid.hlsl", "CSColourBase"),
                               context.compute("modules/bounce/pyramid.hlsl", "CSColourDown")};
    m_pipelines.ambient     = {context.compute("modules/bounce/ambient.hlsl", "CSAmbientMarch"),
                               context.compute("modules/bounce/ambient.hlsl", "CSAmbientUpsample")};
    m_pipelines.denoise     = {context.compute("modules/bounce/denoise.hlsl", "CSDenoiseTemporal"),
                               context.compute("modules/bounce/denoise.hlsl", "CSDenoiseSpatial")};
    m_pipelines.reflections = {context.compute("modules/bounce/reflect.hlsl", "CSReflectTrace"),
                               context.compute("modules/bounce/reflect.hlsl", "CSReflectResolve"),
                               context.compute("modules/bounce/reflect.hlsl", "CSReflectUpsample")};
    m_pipelines.debug       = context.compute("modules/bounce/debug.hlsl", "CSScreenDebug");
}

void BounceModule::record(RecordPoint point, RecordContext& context)
{
    SceneView&          view    = context.view;
    const RenderScene&  rs      = context.scene;
    RGBuilder&          builder = context.builder;
    ViewState&          state   = view.state();
    const ScreenInputs* screen  = context.blackboard.find<ScreenInputs>();
    if (!state.screen || !screen)
    {
        return;
    }

    if (point == RecordPoint::Debug && view.screen_debug_mode() != 0)
    {
        context.blackboard.find<SurfaceImages>()->color =
            add_screen_debug_pass(view, builder, m_pipelines, *screen, context.blackboard.add<ScreenLightingHandles>());
        return;
    }
    // Kept for the next frame where nothing accumulates one. Debug views hold display colours, which must not be read
    // back as light.
    if (point == RecordPoint::Image && !state.temporal && rs.screen.reads_lit_colour() && view.scene_debug_mode() == 0)
    {
        add_colour_history(view, builder, m_pipelines.pyramids, context.blackboard.find<SurfaceImages>()->color,
                           context.blackboard.find<RGHistoryTextureHandles>()->current);
    }
    if (point != RecordPoint::AfterGeometry)
    {
        return;
    }

    const MotionHandles&           motion   = *context.blackboard.find<MotionHandles>();
    const RGHistoryTextureHandles& lit      = *context.blackboard.find<RGHistoryTextureHandles>();
    const LightingHandles&         lighting = *context.blackboard.find<LightingHandles>();
    ScreenLightingHandles&         out      = context.blackboard.add<ScreenLightingHandles>();

    // Only reflections march the depth pyramid, and only they and bounce light read the last lit frame.
    const RGTextureHandle closest = rs.screen.reflections
                                        ? add_depth_pyramid(view, builder, m_pipelines.pyramids, screen->depth)
                                        : RGTextureHandle{};
    RGTextureHandle       colour;
    if (rs.screen.reads_lit_colour())
    {
        // Read before this frame's lit colour replaces the pre-exposure it was stored at.
        const float scale = lit.previous_valid ? state.pre_exposure / state.history_pre_exposure : 0.0f;
        colour            = add_colour_pyramid(view, builder, m_pipelines.pyramids, lit.previous, scale);
    }
    if (rs.screen.ambient_occlusion || rs.screen.gi)
    {
        out = add_ambient_pass(view, rs, builder, m_pipelines, *screen, motion.velocity, colour, lighting);
    }
    if (rs.screen.reflections)
    {
        add_reflection_pass(view, rs, builder, m_pipelines, *screen, motion.velocity, closest, colour, out, lighting);
    }

    RGBindingSet& bindings = context.blackboard.add<Published<IndirectRole>>().bindings;
    bindings.add("g_screen_indirect", out.indirect);
    bindings.add("g_screen_bent", out.bent);
    bindings.add("g_screen_specular", out.specular);
    bindings.add("g_screen_depth", out.view_depth);
}

} // namespace Ignis
