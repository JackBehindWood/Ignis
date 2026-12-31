#include "igpch.h"
#include "AtmosphereModule.h"
#include "Ignis/Rendering/Core/Renderer.h"
#include "Ignis/Rendering/Core/ShaderBinder.h"
#include "Ignis/Rendering/Modules/Atmosphere/SkySettings.h"
#include "Ignis/Rendering/Modules/Contexts.h"
#include "Ignis/Rendering/Passes/LitPass.h"
#include "Ignis/Rendering/Pipeline/SceneView.h"
#include "Ignis/Rendering/RenderGraph/RGBlackboard.h"
#include "Ignis/Rendering/Shaders/ShaderCache.h"

namespace Ignis
{

struct AtmosphereViewState final : ModuleViewState
{
    AtmosphereState   atmosphere;
    AtmosphereHandles handles; // this frame's; none without an atmosphere
    AtmosphereParams  air;
    FogState          fog;
    RGTextureHandle   fog_volume; // this frame's
    float             sky_rotation[2] = {1.0f, 0.0f};
};

namespace
{

// World metres the air volumes reach: the far plane's corners, as far as the sky's scale lets the last slice stand.
float aerial_range(const RenderScene& rs)
{
    const SkySettings& sky        = rs.settings.get<SkySettings>();
    const Math::Mat4f& projection = rs.camera.projection;
    // An orthographic camera's rays do not spread from a point.
    if (!sky.atmosphere || sky.aerial_scale <= 0.0f || projection.m[15] != 0.0f)
    {
        return 0.0f;
    }
    const float longest = k_aerial_max_range * 1000.0f / sky.aerial_scale;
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
    GRIDepthStencilDesc depth;
    depth.depth_test  = true;
    depth.depth_write = false;
    depth.depth_func  = GRICompareFunc::GreaterEqual;
    if (vs && ps)
    {
        m_atmosphere.sky =
            Renderer::get_material_factory().get_or_create(vs, ps, "", Renderer::get_scene_layout(), depth, {}, {});
    }

    m_fog.inject    = context.compute("modules/atmosphere/fog_inject.hlsl");
    m_fog.integrate = context.compute("modules/atmosphere/fog_integrate.hlsl");
    m_fog.sky       = nullptr;
    const Path hdri = context.shaders / "modules/atmosphere/hdri_sky.hlsl";
    vs              = ShaderCache::get().get_or_compile(hdri, GRIShaderStage::Vertex, options);
    ps              = ShaderCache::get().get_or_compile(hdri, GRIShaderStage::Pixel, options);
    if (vs && ps)
    {
        m_fog.sky =
            Renderer::get_material_factory().get_or_create(vs, ps, "", Renderer::get_scene_layout(), depth, {}, {});
    }
}

void AtmosphereModule::prepare(PrepareContext& context)
{
    AtmosphereViewState& state    = context.view.state().state_of<AtmosphereViewState>(*this);
    state.atmosphere.aerial_range = aerial_range(context.scene);
    AirConstants& air             = state.fog.air;
    air.aerial_inverse_range      = state.atmosphere.aerial_range > 0.0f ? 1.0f / state.atmosphere.aerial_range : 0.0f;
    air.fog                       = fog_constants(context.scene, context.view.state(), context.view.volumetric_quality);
}

void AtmosphereModule::record(RecordPoint point, RecordContext& context)
{
    if (point != RecordPoint::BeforeGeometry)
    {
        return;
    }
    const RenderScene&   rs       = context.scene;
    const SkySettings&   settings = rs.settings.get<SkySettings>();
    AtmosphereViewState& state    = context.view.state().state_of<AtmosphereViewState>(*this);
    RGBindingSet&        media    = context.blackboard.add<Published<MediaRole>>().bindings;
    add_atmosphere(context, state, settings, media);

    const FrameUniformAllocator::Allocation air =
        Renderer::get_frame_allocator().allocate(&state.fog.air, sizeof(state.fog.air));
    media.add("g_air", air.buffer, air.offset);

    state.sky_rotation[0]    = rs.frame_data.sky_rotation[0];
    state.sky_rotation[1]    = rs.frame_data.sky_rotation[1];
    state.fog_volume         = {};
    const ViewState& viewing = context.view.state();
    // The first of the frames that accumulate, or a view that does not, starts the froxels over.
    if (!viewing.temporal || viewing.jitter_frame == 1)
    {
        state.fog.history.invalidate();
    }
    const uint32_t mode = context.view.scene_debug_mode();
    if (state.fog.air.fog.volume.x > 0.0f && (mode == 0 || mode == k_fog_debug_mode))
    {
        LightingHandles lighting = context.blackboard.add<LightingHandles>();
        if (const SceneSky* sky = context.blackboard.find<SceneSky>())
        {
            lighting.sky = *sky;
        }
        lighting.media = media;
        if (const auto* shadow = context.blackboard.find<Published<ShadowRole>>())
        {
            lighting.shadow = shadow->bindings;
        }
        if (const AirLight* air = context.blackboard.find<AirLight>())
        {
            lighting.world = air->bindings;
        }
        state.fog_volume = add_fog_passes(context.view, rs, context.builder, lighting, m_fog, state.fog);
        media.add("g_fog_volume", state.fog_volume);
    }
}

void AtmosphereModule::add_atmosphere(RecordContext& context, AtmosphereViewState& state, const SkySettings& settings,
                                      RGBindingSet& media)
{
    const RenderScene& rs = context.scene;
    state.handles         = {};
    if (!settings.atmosphere)
    {
        state.atmosphere.invalidate_light();
        return;
    }
    state.air     = *settings.atmosphere;
    state.handles = add_atmosphere_passes(context.builder, state.atmosphere, m_atmosphere, state.air, rs.sky_camera,
                                          state.atmosphere.aerial_range * settings.aerial_scale * 0.001f);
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

    media.add("g_aerial_scattering", state.handles.aerial_scattering);
    media.add("g_aerial_transmittance", state.handles.aerial_transmittance);
}

void AtmosphereModule::bind_neutral(ShaderBinder& binder) const
{
    const AirConstants clear;
    bind_uniform(binder, "g_air", &clear, sizeof(clear));
    for (const char* name : {"g_aerial_scattering", "g_aerial_transmittance", "g_fog_volume"})
    {
        binder.texture(name, Renderer::get_black_volume());
    }
}

const RGHistoryTexture& AtmosphereModule::fog_history(SceneView& view) const
{
    return view.state().state_of<AtmosphereViewState>(*this).fog.history;
}

const AtmosphereState& AtmosphereModule::atmosphere(SceneView& view) const
{
    return view.state().state_of<AtmosphereViewState>(*this).atmosphere;
}

bool AtmosphereModule::draw_background(SceneView& view, const SkyDraw& sky, const RGResources& resources,
                                       GRICommandList& cmd) const
{
    const AtmosphereViewState& state   = view.state().state_of<AtmosphereViewState>(*this);
    GPUFog                     fog     = view.scene_debug_mode() == 0 ? state.fog.air.fog : GPUFog{};
    GRITexture2D*              froxels = resources.try_get(state.fog_volume);
    if (!state.handles.sky_view.is_valid())
    {
        if (fog.albedo_density.w <= 0.0f)
        {
            return false;
        }
        // A photographed sky's camera is turned into the picture, so the sun turns with it.
        const float  c   = state.sky_rotation[0];
        const float  n   = state.sky_rotation[1];
        Math::Vec4f& sun = fog.sun_direction_falloff;
        const float  x   = sun.x;
        sun.x            = x * c - sun.z * n;
        sun.z            = x * n + sun.z * c;
        draw_fogged_sky(cmd, m_fog, sky, fog, froxels);
        return true;
    }
    draw_atmosphere_sky(cmd, m_atmosphere, state.air, sky.camera, resources.get(state.handles.sky_view),
                        resources.get(state.handles.transmittance), sky.environment.irradiance->get_texture(), froxels,
                        fog);
    return true;
}

} // namespace Ignis
