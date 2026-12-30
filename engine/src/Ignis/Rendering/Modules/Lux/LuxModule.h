#pragma once

#include "Ignis/Rendering/GRI/GRIResource.h"
#include "Ignis/Rendering/Modules/RenderModule.h"
#include "Ignis/Rendering/Modules/Roles.h"

namespace Ignis
{

// Indirect light from the world around a surface, not only from what is on screen: reflection probes so far.
class LuxModule final : public RenderModule
{
public:
    static constexpr StringView k_name = "lux";
    using Provides                     = TypeList<WorldLightRole>;
    // What the probes alone reflect.
    static constexpr uint32_t k_probe_view = 30;

    std::span<const DebugView> debug_views() const override
    {
        static constexpr DebugView k_views[] = {{.mode = k_probe_view, .in_scene = true}};
        return k_views;
    }

    void create_pipelines(PipelineContext& context) override;
    void record(RecordPoint point, RecordContext& context) override;
    void bind_neutral(ShaderBinder& binder) const override;

private:
    GRITexture2DPtr m_no_probes; // bound where nothing is baked
};

} // namespace Ignis
