#pragma once

#include "Ignis/Rendering/Modules/RenderModule.h"
#include "Ignis/Rendering/Modules/Sky/AtmospherePasses.h"
#include "Ignis/Rendering/Modules/Roles.h"

namespace Ignis
{

// The atmosphere, its sky, and the air and fog in front of everything.
class SkyModule final : public RenderModule
{
public:
    static constexpr StringView k_name = "sky";
    using Provides                     = TypeList<MediaRole>;
    using After                        = TypeList<ShadowRole>;

    void create_pipelines(PipelineContext& context) override;
    void prepare(PrepareContext& context) override;
    void record(RecordPoint point, RecordContext& context) override;
    bool draw_background(SceneView& view, const SkyDraw& sky, const RGResources& resources,
                         GRICommandList& cmd) const override;

    // The view's tables and sky light.
    const AtmosphereState& atmosphere(SceneView& view) const;

private:
    AtmospherePipelines m_atmosphere;
};

} // namespace Ignis
