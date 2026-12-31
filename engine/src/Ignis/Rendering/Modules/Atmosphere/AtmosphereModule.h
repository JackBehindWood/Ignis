#pragma once

#include "Ignis/Rendering/Modules/RenderModule.h"
#include "Ignis/Rendering/Modules/Atmosphere/AtmospherePasses.h"
#include "Ignis/Rendering/Modules/Atmosphere/FogPass.h"
#include "Ignis/Rendering/Modules/Roles.h"

namespace Ignis
{

// The atmosphere, its sky, and the air and fog in front of everything.
struct AtmosphereViewState;
struct SkySettings;

inline constexpr uint32_t k_aerial_debug_mode = 28; // the light the air adds
inline constexpr uint32_t k_fog_debug_mode    = 29; // the light the fog adds

class AtmosphereModule final : public RenderModule
{
public:
    static constexpr StringView k_name = "atmosphere";
    using Provides                     = TypeList<MediaRole>;
    using After                        = TypeList<ShadowRole, WorldLightRole>;

    void                       create_pipelines(PipelineContext& context) override;
    std::span<const DebugView> debug_views() const override
    {
        static constexpr DebugView k_views[] = {{.mode = k_aerial_debug_mode, .in_scene = true},
                                                {.mode = k_fog_debug_mode, .in_scene = true}};
        return k_views;
    }
    void prepare(PrepareContext& context) override;
    void record(RecordPoint point, RecordContext& context) override;
    bool draw_background(SceneView& view, const SkyDraw& sky, const RGResources& resources,
                         GRICommandList& cmd) const override;
    void bind_neutral(ShaderBinder& binder) const override;

    // The view's tables and sky light.
    const AtmosphereState& atmosphere(SceneView& view) const;
    // The view's fog froxels, kept for the next frame.
    const RGHistoryTexture& fog_history(SceneView& view) const;

private:
    void add_atmosphere(RecordContext& context, AtmosphereViewState& state, const SkySettings& settings,
                        RGBindingSet& media);

    AtmospherePipelines m_atmosphere;
    FogPipelines        m_fog;
};

} // namespace Ignis
