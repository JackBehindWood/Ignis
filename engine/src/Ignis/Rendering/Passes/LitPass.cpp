#include "igpch.h"
#include "LitPass.h"
#include "Ignis/Rendering/Core/Renderer.h"
#include "Ignis/Rendering/Core/ShaderBinder.h"
#include "Ignis/Rendering/Lighting/LightBuffers.h"
#include "Ignis/Rendering/RenderGraph/RGBuilder.h"

namespace Ignis
{

void read_lighting(RGBuilder& builder, const LightingHandles& lighting)
{
    for (const RGTextureHandle texture :
         {lighting.screen.indirect, lighting.screen.bent, lighting.screen.view_depth, lighting.screen.specular})
    {
        if (texture.is_valid())
        {
            builder.read_texture(texture);
        }
    }
    const AtmosphereHandles& air = lighting.atmosphere;
    for (const RGTextureHandle texture :
         {lighting.fog, lighting.shadows.cascades, lighting.shadows.local, air.sky_view, air.transmittance,
          air.radiance, air.irradiance, air.prefilter, air.aerial_scattering, air.aerial_transmittance})
    {
        if (texture.is_valid())
        {
            builder.read_texture(texture);
        }
    }
    builder.read(lighting.shadow);
    if (lighting.clusters.is_valid())
    {
        builder.read_storage_buffer(lighting.clusters);
    }
}

EnvironmentMaps scene_environment(SceneView& view, const RenderScene& rs, const LightingHandles& lighting)
{
    if (lighting.atmosphere.radiance.is_valid())
    {
        return view.state().atmosphere.environment();
    }
    return rs.has_sky ? Renderer::get_global_cache().get_scene_environment(rs.environment_key) : EnvironmentMaps{};
}

void bind_screen_lighting(ShaderBinder& binder, const RGResources& resources, const ScreenLightingHandles& screen)
{
    const auto bind = [&](const char* name, RGTextureHandle handle)
    {
        if (GRITexture2D* texture = resources.try_get(handle))
        {
            binder.texture(name, texture);
        }
    };
    bind("g_screen_indirect", screen.indirect);
    bind("g_screen_bent", screen.bent);
    bind("g_screen_specular", screen.specular);
    bind("g_screen_depth", screen.view_depth);
}

void bind_lighting(ShaderBinder& binder, SceneView& view, const RGResources& resources, const LightingHandles& lighting,
                   const EnvironmentMaps& environment)
{
    bind_view_frame(view.state(), binder);
    Renderer::bind_ibl(binder, environment);
    bind_lights(binder, view.state().lights, lighting.clusters.is_valid() ? resources.get(lighting.clusters) : nullptr,
                &view.state().shadow_views);
    if (GRITexture2D* atlas = resources.try_get(lighting.shadows.cascades))
    {
        binder.texture("g_shadow_cascades", atlas);
    }
    if (GRITexture2D* atlas = resources.try_get(lighting.shadows.local))
    {
        binder.texture("g_shadow_local", atlas);
    }
    if (GRITexture2D* scattering = resources.try_get(lighting.atmosphere.aerial_scattering))
    {
        binder.texture("g_aerial_scattering", scattering);
        binder.texture("g_aerial_transmittance", resources.get(lighting.atmosphere.aerial_transmittance));
    }
    if (GRITexture2D* froxels = resources.try_get(lighting.fog))
    {
        binder.texture("g_fog_volume", froxels);
    }
    bind_screen_lighting(binder, resources, lighting.screen);
    for (const RGBinding& binding : lighting.shadow)
    {
        if (GRITexture2D* texture = resources.try_get(binding.texture))
        {
            binder.texture(binding.name, texture);
        }
    }
}

MediaInputs read_media(RGBuilder& builder, SceneView& view, const RenderScene& rs, const LightingHandles& lighting)
{
    MediaInputs media;
    media.view                = &view;
    media.lighting.atmosphere = lighting.atmosphere;
    media.lighting.fog        = lighting.fog;
    media.environment         = scene_environment(view, rs, lighting);
    read_lighting(builder, media.lighting);
    return media;
}

void bind_media(ShaderBinder& binder, const RGResources& resources, const MediaInputs& media)
{
    bind_lighting(binder, *media.view, resources, media.lighting, media.environment);
}

namespace
{

bool is_drawn(const Material& material, LitBatches which)
{
    switch (which)
    {
        case LitBatches::Opaque:
            return !material.is_transparent();
        case LitBatches::Blended:
            return material.is_transparent();
        case LitBatches::WithoutGBuffer:
            return !material.is_transparent() && !material.get_gbuffer_entry();
        case LitBatches::All:
            break;
    }
    return true;
}

} // namespace

void draw_lit_batches(SceneView& view, const RGResources& resources, GRICommandList& cmd,
                      const LightingHandles& lighting, const EnvironmentMaps& environment, LitBatches which)
{
    ViewState& state = view.state();
    if (state.fwd_batches.empty() || !state.frame_buffers().entity_data || !state.frame_buffers().visible_indices ||
        !bind_scene_geometry(cmd))
    {
        return;
    }
    const uint32_t         depth_count = static_cast<uint32_t>(state.depth_batches.size());
    const PipelineEntry*   current     = nullptr;
    const Material*        current_mat = nullptr;
    Optional<ShaderBinder> binder;
    for (uint32_t i = 0; i < static_cast<uint32_t>(state.fwd_batches.size()); ++i)
    {
        const DrawBatch& batch = state.fwd_batches[i];
        if (!is_drawn(*batch.material, which))
        {
            continue;
        }
        if (batch.pipeline != current)
        {
            current     = batch.pipeline;
            current_mat = nullptr;
            binder.emplace(cmd, *current);
            bind_lighting(*binder, view, resources, lighting, environment);
            bind_instances(state, *binder);
        }
        cmd.set_front_face(batch.mirrored);
        if (batch.material != current_mat)
        {
            // A blended surface has the screen data of what is behind it.
            if (batch.material->is_transparent())
            {
                Renderer::bind_no_screen_lighting(*binder);
            }
            GRIBuffer* params = batch.material->get_params_buffer() ? batch.material->get_params_buffer()
                                                                    : Renderer::get_default_material_params();
            binder->uniform_buffer("g_material", params);
            current_mat = batch.material;
        }
        cmd.draw_indexed_primitives_indirect(state.frame_buffers().draw_args.get(),
                                             (depth_count + i) * static_cast<uint32_t>(sizeof(DrawIndexedArguments)));
    }
}

SkyDraw make_sky_draw(SceneView& view, const RenderScene& rs, const LightingHandles& lighting)
{
    // Jittered with the geometry, so the horizon and the sun's disc are anti-aliased too.
    const Math::Vec2f jitter = view.state().jitter;
    SkyCamera         camera = rs.sky_camera;
    const Math::Vec3f scale  = view.state().sky_scale;
    camera.scale             = {scale.x, scale.y, scale.z, 0.0f};
    camera.right.w           = view.state().post.exposure;
    camera.forward.x -= camera.right.x * jitter.x + camera.up.x * jitter.y;
    camera.forward.y -= camera.right.y * jitter.x + camera.up.y * jitter.y;
    camera.forward.z -= camera.right.z * jitter.x + camera.up.z * jitter.y;
    GPUFog fog = view.scene_debug_mode() == 0 ? view.state().fog : GPUFog{};
    if (!rs.atmosphere)
    {
        // A photographed sky's camera is turned into the picture, so the sun turns with it.
        const float  c   = rs.frame_data.sky_rotation[0];
        const float  n   = rs.frame_data.sky_rotation[1];
        Math::Vec4f& sun = fog.sun_direction_falloff;
        const float  x   = sun.x;
        sun.x            = x * c - sun.z * n;
        sun.z            = x * n + sun.z * c;
    }
    return {rs.has_sky && view.scene_debug_mode() == 0,
            scene_environment(view, rs, lighting),
            camera,
            rs.atmosphere,
            lighting.atmosphere,
            fog,
            lighting.fog};
}

void draw_scene_sky(const SkyDraw& sky, const RGResources& resources, GRICommandList& cmd)
{
    if (!sky.enabled)
    {
        return;
    }
    if (sky.air && sky.atmosphere.sky_view.is_valid())
    {
        draw_atmosphere_sky(cmd, Renderer::get_global_cache().get_atmosphere_pipelines(), *sky.air, sky.camera,
                            resources.get(sky.atmosphere.sky_view), resources.get(sky.atmosphere.transmittance),
                            sky.environment.irradiance->get_texture(), resources.try_get(sky.fog_volume), sky.fog);
        return;
    }
    Renderer::draw_sky(cmd, Renderer::get_frame_allocator(), sky.environment, sky.camera, false, sky.fog,
                       resources.try_get(sky.fog_volume));
}

} // namespace Ignis
