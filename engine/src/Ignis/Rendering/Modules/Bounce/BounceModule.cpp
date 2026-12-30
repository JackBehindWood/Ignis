#include "igpch.h"
#include "BounceModule.h"
#include "Ignis/Rendering/Core/ShaderBinder.h"
#include "Ignis/Rendering/Core/Renderer.h"
#include "Ignis/Rendering/Modules/Contexts.h"
#include "Ignis/Rendering/Passes/LitPass.h"
#include "Ignis/Rendering/Passes/MotionPass.h"
#include "Ignis/Rendering/Pipeline/FrameData.h"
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

namespace
{

// As ScreenSettings in Indirect.hlsl.
struct ScreenConstants
{
    float direct_occlusion = 0.0f; // how much screen occlusion darkens direct light
    float gi               = 0.0f; // bounced light is on
    float padding[2]       = {};
};

} // namespace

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

BounceViewState& BounceModule::view_state(SceneView& view) const
{
    return view.state().state_of<BounceViewState>(*this);
}

void BounceModule::configure(ViewRequest& request)
{
    const ScreenEffectSettings& settings = request.scene.settings.get<ScreenEffectSettings>();
    // The material and direct light views show nothing the effects change.
    const uint32_t shown = request.view.scene_debug_mode();
    if (request.view.screen_effects && settings.any() && (shown == 0 || shown >= 9))
    {
        request.needs.surfaces = true;
        request.needs.lit_history |= settings.reads_lit_colour();
    }
}

void BounceModule::prepare(PrepareContext& context)
{
    const ViewState& state  = context.view.state();
    BounceViewState& bounce = view_state(context.view);
    if (bounce.width != state.width || bounce.height != state.height || bounce.samples != state.samples)
    {
        bounce         = {};
        bounce.width   = state.width;
        bounce.height  = state.height;
        bounce.samples = state.samples;
    }
    if (!state.history_valid || !state.needs.surfaces)
    {
        bounce.ambient_history.invalidate();
        bounce.reflection_history.invalidate();
    }
}

void BounceModule::record(RecordPoint point, RecordContext& context)
{
    SceneView&                  view    = context.view;
    const RenderScene&          rs      = context.scene;
    RGBuilder&                  builder = context.builder;
    ViewState&                  state   = view.state();
    BounceViewState&            bounce  = view_state(view);
    const ScreenEffectSettings& effects = rs.settings.get<ScreenEffectSettings>();
    const ScreenInputs*         screen  = context.blackboard.find<ScreenInputs>();
    if (!state.needs.surfaces || !screen)
    {
        return;
    }

    if (point == RecordPoint::Debug && screen_debug_mode(view.debug_mode) != 0)
    {
        context.blackboard.find<SurfaceImages>()->color = add_screen_debug_pass(
            view, bounce, builder, m_pipelines, *screen, context.blackboard.add<ScreenLightingHandles>());
        return;
    }
    // Kept for the next frame where nothing accumulates one. Debug views hold display colours, which must not be read
    // back as light.
    if (point == RecordPoint::Image && !state.temporal && effects.reads_lit_colour() && view.scene_debug_mode() == 0)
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
    const RGTextureHandle closest = effects.reflections
                                        ? add_depth_pyramid(view, bounce, builder, m_pipelines.pyramids, screen->depth)
                                        : RGTextureHandle{};
    RGTextureHandle       colour;
    if (effects.reads_lit_colour())
    {
        // Read before this frame's lit colour replaces the pre-exposure it was stored at.
        const float scale = lit.previous_valid ? state.pre_exposure / state.history_pre_exposure : 0.0f;
        colour            = add_colour_pyramid(view, bounce, builder, m_pipelines.pyramids, lit.previous, scale);
    }
    if (effects.ambient_occlusion || effects.gi)
    {
        out = add_ambient_pass(view, bounce, rs, builder, m_pipelines, *screen, motion.velocity, colour, lighting);
    }
    if (effects.reflections)
    {
        add_reflection_pass(view, bounce, rs, builder, m_pipelines, *screen, motion.velocity, closest, colour, out,
                            lighting);
    }

    RGBindingSet& bindings = context.blackboard.add<Published<IndirectRole>>().bindings;
    bindings.add("g_screen_indirect", out.indirect);
    bindings.add("g_screen_bent", out.bent);
    bindings.add("g_screen_specular", out.specular);
    bindings.add("g_screen_depth", out.view_depth);

    const ScreenConstants constants{Math::clamp(effects.ao_direct, 0.0f, 1.0f), effects.gi ? 1.0f : 0.0f};
    const FrameUniformAllocator::Allocation block =
        Renderer::get_frame_allocator().allocate(&constants, sizeof(constants));
    bindings.add("g_screen", block.buffer, block.offset);
}

void BounceModule::bind_neutral(ShaderBinder& binder) const
{
    const ScreenConstants clear{};
    bind_uniform(binder, "g_screen", &clear, sizeof(clear));
    bind_unseen(binder);
}

void BounceModule::bind_unseen(ShaderBinder& binder) const
{
    // Black's zero alpha says there is no data.
    for (const char* name : {"g_screen_indirect", "g_screen_bent", "g_screen_specular", "g_screen_depth"})
    {
        binder.texture(name, Renderer::get_black_texture());
    }
}

} // namespace Ignis
