#include "igpch.h"
#include "AtmosphereModule.h"
#include "Ignis/Rendering/Core/Renderer.h"
#include "Ignis/Rendering/Modules/Contexts.h"
#include "Ignis/Rendering/Passes/LitPass.h"
#include "Ignis/Rendering/Pipeline/SceneView.h"
#include "Ignis/Rendering/RenderGraph/RGBlackboard.h"
#include "Ignis/Rendering/Shaders/ShaderCache.h"

namespace Ignis
{

namespace
{

struct AtmosphereViewState final : ModuleViewState
{
    AtmosphereState   atmosphere;
    AtmosphereHandles handles; // this frame's; none without an atmosphere
    AtmosphereParams  air;
};

// World metres the air volumes reach: the far plane's corners, as far as the sky's scale lets the last slice stand.
float aerial_range(const RenderScene& rs)
{
    const Math::Mat4f& projection = rs.camera.projection;
    // An orthographic camera's rays do not spread from a point.
    if (!rs.atmosphere || rs.aerial_scale <= 0.0f || projection.m[15] != 0.0f)
    {
        return 0.0f;
    }
    const float longest = k_aerial_max_range * 1000.0f / rs.aerial_scale;
    if (projection.m[10] == 0.0f)
    {
        return longest;
    }
    const float x = 1.0f / projection.m[0];
    const float y = 1.0f / projection.m[5];
    return Math::min(Math::abs(projection.m[14] / projection.m[10]) * Math::sqrt(1.0f + x * x + y * y), longest);
}

} // namespace

void AtmosphereModule::create_pipelines(PipelineContext& context)
{
    m_atmosphere.transmittance = context.compute("modules/atmosphere/transmittance.hlsl");
    m_atmosphere.multiscatter  = context.compute("modules/atmosphere/multiscatter.hlsl");
    m_atmosphere.sky_view      = context.compute("modules/atmosphere/sky_view.hlsl");
    m_atmosphere.capture       = context.compute("modules/atmosphere/capture.hlsl");
    m_atmosphere.downsample    = context.compute("modules/atmosphere/downsample.hlsl");
    m_atmosphere.irradiance    = context.compute("ibl/irradiance.hlsl");
    m_atmosphere.prefilter     = context.compute("ibl/prefilter.hlsl", "CSPrefilter");
    m_atmosphere.aerial        = context.compute("modules/atmosphere/aerial.hlsl");

    const Path              source = context.shaders / "modules/atmosphere/atmosphere_sky.hlsl";
    ShaderCompilerOptions   options;
    SharedPtr<RenderShader> vs = ShaderCache::get().get_or_compile(source, GRIShaderStage::Vertex, options);
    SharedPtr<RenderShader> ps = ShaderCache::get().get_or_compile(source, GRIShaderStage::Pixel, options);
    m_atmosphere.sky           = nullptr;
    if (vs && ps)
    {
        GRIDepthStencilDesc depth;
        depth.depth_test  = true;
        depth.depth_write = false;
        depth.depth_func  = GRICompareFunc::GreaterEqual;
        m_atmosphere.sky =
            Renderer::get_material_factory().get_or_create(vs, ps, "", Renderer::get_scene_layout(), depth, {}, {});
    }
}

void AtmosphereModule::prepare(PrepareContext& context)
{
    AtmosphereViewState& state    = context.view.state().state_of<AtmosphereViewState>(*this);
    state.atmosphere.aerial_range = aerial_range(context.scene);
    context.frame.aerial_inverse_range =
        state.atmosphere.aerial_range > 0.0f ? 1.0f / state.atmosphere.aerial_range : 0.0f;
}

void AtmosphereModule::record(RecordPoint point, RecordContext& context)
{
    if (point != RecordPoint::BeforeGeometry)
    {
        return;
    }
    const RenderScene&   rs    = context.scene;
    AtmosphereViewState& state = context.view.state().state_of<AtmosphereViewState>(*this);
    state.handles              = {};
    if (!rs.atmosphere)
    {
        state.atmosphere.invalidate_light();
        return;
    }
    state.air     = *rs.atmosphere;
    state.handles = add_atmosphere_passes(context.builder, state.atmosphere, m_atmosphere, state.air, rs.sky_camera,
                                          state.atmosphere.aerial_range * rs.aerial_scale * 0.001f);
    if (!state.handles.radiance.is_valid())
    {
        return;
    }
    SceneSky& sky   = context.blackboard.add<SceneSky>();
    sky.environment = state.atmosphere.environment();
    sky.reads.add("g_sky_view", state.handles.sky_view);
    sky.reads.add("g_transmittance", state.handles.transmittance);
    sky.reads.add("g_sky_radiance", state.handles.radiance);
    sky.reads.add("g_sky_irradiance", state.handles.irradiance);
    sky.reads.add("g_sky_prefilter", state.handles.prefilter);

    RGBindingSet& media = context.blackboard.add<Published<MediaRole>>().bindings;
    media.add("g_aerial_scattering", state.handles.aerial_scattering);
    media.add("g_aerial_transmittance", state.handles.aerial_transmittance);
}

const AtmosphereState& AtmosphereModule::atmosphere(SceneView& view) const
{
    return view.state().state_of<AtmosphereViewState>(*this).atmosphere;
}

bool AtmosphereModule::draw_background(SceneView& view, const SkyDraw& sky, const RGResources& resources,
                                       GRICommandList& cmd) const
{
    const AtmosphereViewState& state = view.state().state_of<AtmosphereViewState>(*this);
    if (!state.handles.sky_view.is_valid())
    {
        return false;
    }
    draw_atmosphere_sky(cmd, m_atmosphere, state.air, sky.camera, resources.get(state.handles.sky_view),
                        resources.get(state.handles.transmittance), sky.environment.irradiance->get_texture(),
                        resources.try_get(sky.fog_volume), sky.fog);
    return true;
}

} // namespace Ignis
