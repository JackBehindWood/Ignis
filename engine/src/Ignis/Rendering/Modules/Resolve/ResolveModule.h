#pragma once

#include "Ignis/Rendering/Modules/RenderModule.h"
#include "Ignis/Rendering/Modules/Resolve/SmaaPass.h"
#include "Ignis/Rendering/Modules/Resolve/TemporalPass.h"
#include "Ignis/Rendering/Modules/Roles.h"

namespace Ignis
{

// The accumulation itself: motion, then rejection.
inline constexpr uint32_t k_first_temporal_debug_mode = 15;
inline constexpr uint32_t k_last_temporal_debug_mode  = 16;

// Anti-aliasing: multisampling under forward+, the temporal accumulation and SMAA.
class ResolveModule final : public RenderModule
{
public:
    static constexpr StringView k_name = "resolve";
    using Provides                     = TypeList<ResolveRole>;

    uint32_t scene_samples(uint32_t wanted) const override
    {
        return wanted;
    }
    void                       create_pipelines(PipelineContext& context) override;
    std::span<const DebugView> debug_views() const override
    {
        static constexpr DebugView k_views[] = {{.mode = k_first_temporal_debug_mode},
                                                {.mode = k_last_temporal_debug_mode}};
        return k_views;
    }
    void configure(ViewRequest& request) override;
    void record(RecordPoint point, RecordContext& context) override;

private:
    SharedPtr<Material> m_colour_resolve;
    TemporalMaterials   m_temporal;
    SmaaPipelines       m_smaa;
};

} // namespace Ignis
