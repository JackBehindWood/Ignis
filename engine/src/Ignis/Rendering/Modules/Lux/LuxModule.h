#pragma once

#include "Ignis/Rendering/Core/PipelineEntry.h"
#include "Ignis/Rendering/GRI/GRIResource.h"
#include "Ignis/Rendering/RayTracing/RayScene.h"
#include "Ignis/Rendering/Modules/RenderModule.h"
#include "Ignis/Rendering/Modules/Roles.h"
#include "Ignis/Rendering/RenderGraph/RGBindingSet.h"

namespace Ignis
{

// Indirect light from the world around a surface, not only from what is on screen: reflection probes so far.
struct ProbeSet;
struct ScreenInputs;

class LuxModule final : public RenderModule
{
public:
    static constexpr StringView k_name = "lux";
    using Provides                     = TypeList<WorldLightRole>;
    // What the probes alone reflect.
    static constexpr uint32_t k_probe_view = 30;
    // Primary rays against the ray tracing scene.
    static constexpr uint32_t k_ray_view = 31;
    // The volumes' probes as spheres, over the same rays.
    static constexpr uint32_t k_volume_view = 32;

    std::span<const DebugView> debug_views() const override
    {
        static constexpr DebugView k_views[] = {
            {.mode = k_probe_view, .in_scene = true}, {.mode = k_ray_view}, {.mode = k_volume_view}};
        return k_views;
    }

    void create_pipelines(PipelineContext& context) override;
    void configure(ViewRequest& request) override;
    void record(RecordPoint point, RecordContext& context) override;
    void bind_neutral(ShaderBinder& binder) const override;

private:
    void record_ray_view(RecordContext& context);
    void add_gather(RecordContext& context, const ScreenInputs& screen, const ProbeSet& set, RGTextureHandle& light,
                    RGTextureHandle& guide);

    GRITexture2DPtr                 m_no_probes; // bound where nothing is baked
    GRIBufferPtr                    m_no_volumes;
    GRITexture2DPtr                 m_no_gather;
    SharedPtr<ComputePipelineEntry> m_gather;
    SharedPtr<ComputePipelineEntry> m_rays;
    SharedPtr<ComputePipelineEntry> m_show;
    SharedPtr<ComputePipelineEntry> m_show_probes;
    RayScene                        m_ray_scene;
};

} // namespace Ignis
