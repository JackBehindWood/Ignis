#include "igpch.h"
#include "ShadowModule.h"
#include "Ignis/Rendering/Core/Renderer.h"
#include "Ignis/Rendering/Core/ShaderBinder.h"
#include "Ignis/Rendering/Modules/Shadow/ContactShadowSettings.h"
#include "Ignis/Rendering/Modules/Contexts.h"
#include "Ignis/Rendering/Passes/ShadowPass.h"
#include "Ignis/Rendering/Pipeline/RenderScene.h"
#include "Ignis/Rendering/Pipeline/SceneView.h"
#include "Ignis/Rendering/RenderGraph/RGBlackboard.h"
#include "Ignis/Rendering/Modules/Shadow/AtlasDebugPass.h"
#include "Ignis/Rendering/Modules/Shadow/ContactShadowPass.h"

namespace Ignis
{

namespace
{

// Only the sun's, and only where the lit image or the shadow view shows it.
bool wants_contact(const SceneView& view, const RenderScene& rs)
{
    const uint32_t shown = view.scene_debug_mode();
    return view.screen_effects && view.shadow_quality != ShadowQuality::Low &&
           rs.settings.get<ContactShadowSettings>().length > 0.0f && (shown == 0 || shown == k_shadow_debug_mode) &&
           std::any_of(rs.lights.begin(), rs.lights.end(), [](const GPULightData& light)
                       { return light.type == LightType::Directional && light.shadow_index >= 0; });
}

} // namespace

void ShadowModule::create_pipelines(PipelineContext& context)
{
    m_contact     = context.compute("modules/shadow/contact.hlsl");
    m_atlas_debug = context.compute("modules/shadow/atlas_debug.hlsl");
}

void ShadowModule::bind_unseen(ShaderBinder& binder) const
{
    binder.texture("g_contact", Renderer::get_black_texture());
}

void ShadowModule::configure(ViewRequest& request)
{
    request.needs.flat_depth |= wants_contact(request.view, request.scene);
}

void ShadowModule::record(RecordPoint point, RecordContext& context)
{
    SurfaceImages* images = context.blackboard.find<SurfaceImages>();
    if (point == RecordPoint::AfterGeometry && m_contact && wants_contact(context.view, context.scene))
    {
        context.blackboard.add<Published<ShadowRole>>().bindings.add(
            "g_contact",
            add_contact_shadow_pass(context.view, context.scene, context.builder, *m_contact, images->flat_depth));
    }
    if (point == RecordPoint::Debug && m_atlas_debug && context.view.debug_mode == k_atlas_debug_mode)
    {
        const ShadowAtlases* atlases = context.blackboard.find<ShadowAtlases>();
        images->color                = add_shadow_atlas_debug_pass(context.view, context.builder, *m_atlas_debug,
                                                                   atlases ? *atlases : ShadowAtlases{});
    }
}

} // namespace Ignis
