#pragma once

#include "Ignis/Rendering/Modules/RenderModule.h"
#include "Ignis/Rendering/Modules/Resolve/TemporalPass.h"
#include "Ignis/Rendering/Modules/Roles.h"

namespace Ignis
{

// Anti-aliasing: multisampling under forward+, and the temporal accumulation.
class ResolveModule final : public RenderModule
{
public:
    static constexpr StringView k_name = "resolve";
    using Provides                     = TypeList<ResolveRole>;

    uint32_t scene_samples(uint32_t wanted) const override
    {
        return wanted;
    }
    void create_pipelines(PipelineContext& context) override;
    void configure(ViewRequest& request) override;
    void record(RecordPoint point, RecordContext& context) override;

private:
    SharedPtr<Material> m_colour_resolve;
    TemporalMaterials   m_temporal;
};

} // namespace Ignis
