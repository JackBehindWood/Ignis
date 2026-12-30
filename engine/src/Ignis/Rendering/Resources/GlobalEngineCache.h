#pragma once

#include "Ignis/Rendering/Sky/Atmosphere.h"
#include "Ignis/Rendering/Sky/Environment.h"
#include "Ignis/Rendering/Sky/EnvironmentRegistry.h"
#include "Ignis/Rendering/Resources/RenderTexture2D.h"
#include "Ignis/Rendering/Shaders/RenderShader.h"
#include "Ignis/Rendering/Resources/Material.h"
#include "Ignis/Rendering/Core/PipelineEntry.h"
#include "Ignis/Rendering/GRI/GRIDefinitions.h"
#include "Ignis/Rendering/Resources/ScreenPipelines.h"

namespace Ignis
{

struct FogPipelines
{
    SharedPtr<ComputePipelineEntry> inject;
    SharedPtr<ComputePipelineEntry> integrate;
};

class GlobalEngineCache
{
public:
    SharedPtr<RenderTexture2D> get_brdf_lut() const
    {
        SharedLock lock(m_mutex);
        return m_brdf_lut;
    }
    void set_brdf_lut(SharedPtr<RenderTexture2D> lut)
    {
        UniqueLock lock(m_mutex);
        m_brdf_lut = std::move(lut);
    }

    // The procedural sky; previews use it whatever the open scene holds.
    EnvironmentMaps get_default_environment() const
    {
        SharedLock lock(m_mutex);
        return m_default_environment;
    }
    void set_default_environment(EnvironmentMaps maps)
    {
        UniqueLock lock(m_mutex);
        m_default_environment = std::move(maps);
    }

    // The maps a scene's sky names: the default until that sky is loaded, nothing for a sky set to none.
    EnvironmentMaps get_scene_environment(const String& key = {})
    {
        UniqueLock             lock(m_mutex);
        const EnvironmentMaps* found = m_environments.find(key);
        if (!found && !key.empty())
        {
            found = m_environments.find({});
        }
        return found ? *found : m_default_environment;
    }
    // For the sky without a name; empty maps take it out again.
    void set_scene_environment(EnvironmentMaps maps)
    {
        UniqueLock lock(m_mutex);
        if (maps)
        {
            m_environments.set({}, std::move(maps));
        }
        else
        {
            m_environments.erase({});
        }
    }
    void set_no_scene_environment()
    {
        UniqueLock lock(m_mutex);
        m_environments.set({}, {});
    }
    // The registry itself, for the host that loads skies. Use from the render thread.
    EnvironmentRegistry& environments()
    {
        return m_environments;
    }

    SharedPtr<Material> get_preview_material() const
    {
        SharedLock lock(m_mutex);
        return m_preview_material;
    }
    void set_preview_material(SharedPtr<Material> mat)
    {
        UniqueLock lock(m_mutex);
        m_preview_material = std::move(mat);
    }

    SharedPtr<Material> get_sky_material(bool encoded) const
    {
        SharedLock lock(m_mutex);
        return encoded ? m_sky_encoded_material : m_sky_material;
    }
    void set_sky_materials(SharedPtr<Material> linear, SharedPtr<Material> encoded)
    {
        UniqueLock lock(m_mutex);
        m_sky_material         = std::move(linear);
        m_sky_encoded_material = std::move(encoded);
    }

    // Develops the scene's linear image, into a display target or a linear one for the output pass.
    SharedPtr<Material> get_develop_material(bool passthrough, bool linear_out) const
    {
        SharedLock lock(m_mutex);
        return m_develop[passthrough][linear_out];
    }
    void set_develop_material(bool passthrough, bool linear_out, SharedPtr<Material> material)
    {
        UniqueLock lock(m_mutex);
        m_develop[passthrough][linear_out] = std::move(material);
    }

    SharedPtr<Material> get_output_material(bool passthrough) const
    {
        SharedLock lock(m_mutex);
        return m_output[passthrough];
    }
    SharedPtr<Material> get_bloom_material(bool up) const
    {
        SharedLock lock(m_mutex);
        return m_bloom[up];
    }
    void set_bloom_material(bool up, SharedPtr<Material> material)
    {
        UniqueLock lock(m_mutex);
        m_bloom[up] = std::move(material);
    }

    // A 3D table that leaves every colour as it is, for when a scene has none.
    GRITexture2DPtr get_identity_lut() const
    {
        SharedLock lock(m_mutex);
        return m_identity_lut;
    }
    void set_identity_lut(GRITexture2DPtr table)
    {
        UniqueLock lock(m_mutex);
        m_identity_lut = std::move(table);
    }

    void set_output_material(bool passthrough, SharedPtr<Material> material)
    {
        UniqueLock lock(m_mutex);
        m_output[passthrough] = std::move(material);
    }

    SharedPtr<RenderShader> get_pbr_vs() const
    {
        SharedLock lock(m_mutex);
        return m_pbr_vs;
    }
    SharedPtr<RenderShader> get_pbr_ps() const
    {
        SharedLock lock(m_mutex);
        return m_pbr_ps;
    }
    SharedPtr<RenderShader> get_pbr_ps_masked() const
    {
        SharedLock lock(m_mutex);
        return m_pbr_ps_masked;
    }
    SharedPtr<RenderShader> get_pbr_depth_ps() const
    {
        SharedLock lock(m_mutex);
        return m_pbr_depth_ps;
    }
    void set_pbr_shaders(SharedPtr<RenderShader> vs, SharedPtr<RenderShader> ps,
                         SharedPtr<RenderShader> ps_masked = nullptr, SharedPtr<RenderShader> depth_ps = nullptr)
    {
        UniqueLock lock(m_mutex);
        m_pbr_vs        = std::move(vs);
        m_pbr_ps        = std::move(ps);
        m_pbr_ps_masked = std::move(ps_masked);
        m_pbr_depth_ps  = std::move(depth_ps);
    }

    SharedPtr<RenderShader> get_gbuffer_ps(bool masked) const
    {
        SharedLock lock(m_mutex);
        return masked ? m_gbuffer_ps_masked : m_gbuffer_ps;
    }
    void set_gbuffer_shaders(SharedPtr<RenderShader> ps, SharedPtr<RenderShader> ps_masked)
    {
        UniqueLock lock(m_mutex);
        m_gbuffer_ps        = std::move(ps);
        m_gbuffer_ps_masked = std::move(ps_masked);
    }
    SharedPtr<RenderShader> get_prepass_ps(bool masked) const
    {
        SharedLock lock(m_mutex);
        return m_prepass_ps[masked];
    }
    void set_prepass_shaders(SharedPtr<RenderShader> ps, SharedPtr<RenderShader> ps_masked)
    {
        UniqueLock lock(m_mutex);
        m_prepass_ps[0] = std::move(ps);
        m_prepass_ps[1] = std::move(ps_masked);
    }
    // Picks the closest sample of a multisampled depth and normal target.
    SharedPtr<Material> get_screen_inputs_material() const
    {
        SharedLock lock(m_mutex);
        return m_screen_inputs;
    }
    void set_screen_inputs_material(SharedPtr<Material> material)
    {
        UniqueLock lock(m_mutex);
        m_screen_inputs = std::move(material);
    }
    // Vertex and pixel shaders of the motion pass: opaque, masked, blended.
    Pair<SharedPtr<RenderShader>, SharedPtr<RenderShader>> get_motion_shaders(uint32_t variant) const
    {
        SharedLock lock(m_mutex);
        return m_motion_shaders[variant];
    }
    void set_motion_shaders(uint32_t variant, SharedPtr<RenderShader> vs, SharedPtr<RenderShader> ps)
    {
        UniqueLock lock(m_mutex);
        m_motion_shaders[variant] = {std::move(vs), std::move(ps)};
    }
    // Clears one atlas tile; the cascades' depth format differs from the local lights'.
    SharedPtr<Material> get_shadow_clear_material(bool cascade) const
    {
        SharedLock lock(m_mutex);
        return m_shadow_clear[cascade];
    }
    void set_shadow_clear_material(bool cascade, SharedPtr<Material> material)
    {
        UniqueLock lock(m_mutex);
        m_shadow_clear[cascade] = std::move(material);
    }

    SharedPtr<Material> get_depth_resolve_material(bool farthest) const
    {
        SharedLock lock(m_mutex);
        return m_depth_resolve[farthest];
    }
    void set_depth_resolve_material(bool farthest, SharedPtr<Material> material)
    {
        UniqueLock lock(m_mutex);
        m_depth_resolve[farthest] = std::move(material);
    }

    SharedPtr<Material> get_colour_resolve_material() const
    {
        SharedLock lock(m_mutex);
        return m_colour_resolve;
    }
    void set_colour_resolve_material(SharedPtr<Material> material)
    {
        UniqueLock lock(m_mutex);
        m_colour_resolve = std::move(material);
    }
    // 0 accumulates; 1 and 2 also write the motion and rejection debug pictures.
    SharedPtr<Material> get_temporal_material(uint32_t debug_view) const
    {
        SharedLock lock(m_mutex);
        return m_temporal[debug_view];
    }
    void set_temporal_material(uint32_t debug_view, SharedPtr<Material> material)
    {
        UniqueLock lock(m_mutex);
        m_temporal[debug_view] = std::move(material);
    }
    SharedPtr<Material> get_deferred_lighting_material() const
    {
        SharedLock lock(m_mutex);
        return m_deferred_lighting;
    }
    void set_deferred_lighting_material(SharedPtr<Material> material)
    {
        UniqueLock lock(m_mutex);
        m_deferred_lighting = std::move(material);
    }

    SharedPtr<RenderShader> get_error_vs() const
    {
        SharedLock lock(m_mutex);
        return m_error_vs;
    }
    SharedPtr<RenderShader> get_error_ps() const
    {
        SharedLock lock(m_mutex);
        return m_error_ps;
    }
    void set_error_shaders(SharedPtr<RenderShader> vs, SharedPtr<RenderShader> ps)
    {
        UniqueLock lock(m_mutex);
        m_error_vs = std::move(vs);
        m_error_ps = std::move(ps);
    }

    void set_pyramid_pipelines(PyramidPipelines pipelines)
    {
        m_pyramids = std::move(pipelines);
    }
    const PyramidPipelines& get_pyramid_pipelines() const
    {
        return m_pyramids;
    }

    void set_ambient_pipelines(AmbientPipelines pipelines)
    {
        m_ambient = std::move(pipelines);
    }
    void set_atlas_debug_pipeline(SharedPtr<ComputePipelineEntry> pipeline)
    {
        m_atlas_debug_pipeline = std::move(pipeline);
    }
    const SharedPtr<ComputePipelineEntry>& get_atlas_debug_pipeline() const
    {
        return m_atlas_debug_pipeline;
    }
    void set_contact_pipeline(SharedPtr<ComputePipelineEntry> pipeline)
    {
        m_contact_pipeline = std::move(pipeline);
    }
    const SharedPtr<ComputePipelineEntry>& get_contact_pipeline() const
    {
        return m_contact_pipeline;
    }
    const AmbientPipelines& get_ambient_pipelines() const
    {
        return m_ambient;
    }

    void set_denoise_pipelines(DenoisePipelines pipelines)
    {
        m_denoise = std::move(pipelines);
    }
    const DenoisePipelines& get_denoise_pipelines() const
    {
        return m_denoise;
    }

    void set_reflection_pipelines(ReflectionPipelines pipelines)
    {
        m_reflections = std::move(pipelines);
    }
    const ReflectionPipelines& get_reflection_pipelines() const
    {
        return m_reflections;
    }

    void set_screen_debug_pipeline(SharedPtr<ComputePipelineEntry> pipeline)
    {
        m_screen_debug = std::move(pipeline);
    }
    SharedPtr<ComputePipelineEntry> get_screen_debug_pipeline() const
    {
        return m_screen_debug;
    }

    void set_cull_pipeline(SharedPtr<ComputePipelineEntry> entry)
    {
        UniqueLock lock(m_mutex);
        m_cull = std::move(entry);
    }

    SharedPtr<ComputePipelineEntry> get_cull_pipeline() const
    {
        SharedLock lock(m_mutex);
        return m_cull;
    }

    void set_exposure_pipelines(SharedPtr<ComputePipelineEntry> histogram, SharedPtr<ComputePipelineEntry> adapt)
    {
        m_histogram = std::move(histogram);
        m_adapt     = std::move(adapt);
    }
    SharedPtr<ComputePipelineEntry> get_histogram_pipeline() const
    {
        return m_histogram;
    }
    SharedPtr<ComputePipelineEntry> get_adapt_pipeline() const
    {
        return m_adapt;
    }

    void set_light_cluster_pipeline(SharedPtr<ComputePipelineEntry> entry)
    {
        UniqueLock lock(m_mutex);
        m_light_clusters = std::move(entry);
    }

    SharedPtr<ComputePipelineEntry> get_light_cluster_pipeline() const
    {
        SharedLock lock(m_mutex);
        return m_light_clusters;
    }

    void set_fog_pipelines(FogPipelines pipelines)
    {
        UniqueLock lock(m_mutex);
        m_fog = std::move(pipelines);
    }

    FogPipelines get_fog_pipelines() const
    {
        SharedLock lock(m_mutex);
        return m_fog;
    }

    void set_atmosphere_pipelines(AtmospherePipelines pipelines)
    {
        UniqueLock lock(m_mutex);
        m_atmosphere = std::move(pipelines);
    }

    AtmospherePipelines get_atmosphere_pipelines() const
    {
        SharedLock lock(m_mutex);
        return m_atmosphere;
    }

    void set_default_texture_indices(uint32_t white, uint32_t normal, uint32_t black, uint32_t gray)
    {
        UniqueLock lock(m_mutex);
        m_default_white_idx  = white;
        m_default_normal_idx = normal;
        m_default_black_idx  = black;
        m_default_gray_idx   = gray;
    }

    uint32_t get_default_white_idx() const
    {
        SharedLock lock(m_mutex);
        return m_default_white_idx;
    }
    uint32_t get_default_normal_idx() const
    {
        SharedLock lock(m_mutex);
        return m_default_normal_idx;
    }
    uint32_t get_default_black_idx() const
    {
        SharedLock lock(m_mutex);
        return m_default_black_idx;
    }
    uint32_t get_default_gray_idx() const
    {
        SharedLock lock(m_mutex);
        return m_default_gray_idx;
    }

    void clear()
    {
        UniqueLock lock(m_mutex);
        m_brdf_lut.reset();
        m_default_environment = {};
        m_environments.clear();
        m_sky_material.reset();
        m_preview_material.reset();
        m_sky_encoded_material.reset();
        m_develop[0][0].reset();
        m_develop[0][1].reset();
        m_develop[1][0].reset();
        m_develop[1][1].reset();
        m_output[0].reset();
        m_output[1].reset();
        m_bloom[0].reset();
        m_bloom[1].reset();
        m_identity_lut.reset();
        m_pbr_vs.reset();
        m_pbr_ps.reset();
        m_pbr_ps_masked.reset();
        m_pbr_depth_ps.reset();
        m_gbuffer_ps.reset();
        m_gbuffer_ps_masked.reset();
        m_deferred_lighting.reset();
        m_prepass_ps[0].reset();
        m_prepass_ps[1].reset();
        m_screen_inputs.reset();
        m_pyramids             = {};
        m_ambient              = {};
        m_contact_pipeline     = nullptr;
        m_atlas_debug_pipeline = nullptr;
        m_denoise              = {};
        m_reflections          = {};
        m_screen_debug.reset();
        m_error_vs.reset();
        m_error_ps.reset();
        m_cull.reset();
        m_light_clusters.reset();
        m_histogram.reset();
        m_adapt.reset();
        m_atmosphere         = {};
        m_fog                = {};
        m_default_white_idx  = 0;
        m_default_normal_idx = 0;
        m_default_black_idx  = 0;
        m_default_gray_idx   = 0;
    }

private:
    mutable SharedMutex                                    m_mutex;
    SharedPtr<RenderTexture2D>                             m_brdf_lut;
    EnvironmentMaps                                        m_default_environment;
    EnvironmentRegistry                                    m_environments;
    SharedPtr<Material>                                    m_sky_material;
    SharedPtr<Material>                                    m_preview_material;
    SharedPtr<Material>                                    m_sky_encoded_material;
    SharedPtr<Material>                                    m_develop[2][2];
    SharedPtr<Material>                                    m_output[2];
    SharedPtr<Material>                                    m_bloom[2];
    GRITexture2DPtr                                        m_identity_lut;
    SharedPtr<RenderShader>                                m_pbr_vs;
    SharedPtr<RenderShader>                                m_pbr_ps;
    SharedPtr<RenderShader>                                m_pbr_ps_masked;
    SharedPtr<RenderShader>                                m_pbr_depth_ps;
    SharedPtr<RenderShader>                                m_gbuffer_ps;
    SharedPtr<RenderShader>                                m_gbuffer_ps_masked;
    SharedPtr<Material>                                    m_deferred_lighting;
    SharedPtr<RenderShader>                                m_prepass_ps[2];
    SharedPtr<Material>                                    m_screen_inputs;
    PyramidPipelines                                       m_pyramids;
    AmbientPipelines                                       m_ambient;
    SharedPtr<ComputePipelineEntry>                        m_contact_pipeline;
    SharedPtr<ComputePipelineEntry>                        m_atlas_debug_pipeline;
    DenoisePipelines                                       m_denoise;
    ReflectionPipelines                                    m_reflections;
    SharedPtr<ComputePipelineEntry>                        m_screen_debug;
    Pair<SharedPtr<RenderShader>, SharedPtr<RenderShader>> m_motion_shaders[3];
    SharedPtr<Material>                                    m_depth_resolve[2];
    SharedPtr<Material>                                    m_shadow_clear[2];
    SharedPtr<Material>                                    m_colour_resolve;
    SharedPtr<Material>                                    m_temporal[3];
    SharedPtr<RenderShader>                                m_error_vs;
    SharedPtr<RenderShader>                                m_error_ps;
    SharedPtr<ComputePipelineEntry>                        m_cull;
    SharedPtr<ComputePipelineEntry>                        m_light_clusters;
    SharedPtr<ComputePipelineEntry>                        m_histogram;
    SharedPtr<ComputePipelineEntry>                        m_adapt;
    AtmospherePipelines                                    m_atmosphere;
    FogPipelines                                           m_fog;
    uint32_t                                               m_default_white_idx  = 0;
    uint32_t                                               m_default_normal_idx = 0;
    uint32_t                                               m_default_black_idx  = 0;
    uint32_t                                               m_default_gray_idx   = 0;
};

} // namespace Ignis
