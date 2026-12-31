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
    m_page_debug  = context.compute("modules/shadow/virtual/debug.hlsl");
    m_virtual     = create_virtual_shadow_pipelines(context);
}

void ShadowModule::bind_unseen(ShaderBinder& binder) const
{
    binder.texture("g_contact", Renderer::get_black_texture());
}

VirtualShadowStats ShadowModule::page_stats(SceneView& view) const
{
    const VirtualShadowState& state = view.state().state_of<VirtualShadowState>(*this);
    if (!state.counts)
    {
        return {};
    }
    // As allocate.hlsl numbers them.
    const auto* counts = static_cast<const uint32_t*>(state.counts->get_mapped_data());
    return {counts[5], counts[6], counts[7], counts[4], counts[8]};
}

void ShadowModule::bind_neutral(ShaderBinder& binder) const
{
    bind_unseen(binder);
    bind_no_virtual_shadows(binder, m_virtual);
}

void ShadowModule::configure(ViewRequest& request)
{
    if (request.view.virtual_shadows && request.scene.gpu_culled && m_virtual.clear && m_virtual.cull.fill)
    {
        request.needs.external_shadow_maps = true;
        request.needs.flat_depth           = true;
    }
    request.needs.flat_depth |= wants_contact(request.view, request.scene);
}

void ShadowModule::record(RecordPoint point, RecordContext& context)
{
    SurfaceImages* images    = context.blackboard.find<SurfaceImages>();
    const auto     published = [&]() -> RGBindingSet&
    {
        Published<ShadowRole>* held = context.blackboard.find<Published<ShadowRole>>();
        return held ? held->bindings : context.blackboard.add<Published<ShadowRole>>().bindings;
    };
    if (context.view.state().needs.external_shadow_maps)
    {
        VirtualShadowState& state = context.view.state().state_of<VirtualShadowState>(*this);
        if (point == RecordPoint::BeforeGeometry)
        {
            prepare_virtual_shadows(context, state, m_virtual, published());
        }
        if (point == RecordPoint::AfterGeometry)
        {
            add_virtual_shadow_passes(context, state, m_virtual);
        }
    }
    if (point == RecordPoint::AfterGeometry && m_contact && wants_contact(context.view, context.scene))
    {
        published().add("g_contact", add_contact_shadow_pass(context.view, context.scene, context.builder, *m_contact,
                                                             images->flat_depth));
    }
    if (point == RecordPoint::Debug && m_page_debug && context.view.debug_mode == k_page_debug_mode &&
        context.view.state().needs.external_shadow_maps && images && images->flat_depth.is_valid())
    {
        images->color = add_shadow_page_debug_pass(context, context.view.state().state_of<VirtualShadowState>(*this),
                                                   *m_page_debug, images->flat_depth, images->color);
    }
    if (point == RecordPoint::Debug && m_atlas_debug && context.view.debug_mode == k_atlas_debug_mode)
    {
        const ShadowAtlases* atlases = context.blackboard.find<ShadowAtlases>();
        images->color                = add_shadow_atlas_debug_pass(context.view, context.builder, *m_atlas_debug,
                                                                   atlases ? *atlases : ShadowAtlases{});
    }
}

} // namespace Ignis
