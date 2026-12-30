#pragma once

#include "Ignis/Rendering/Core/PipelineEntry.h"
#include "Ignis/Rendering/Modules/RenderModule.h"
#include "Ignis/Rendering/Modules/Roles.h"

namespace Ignis
{

// Soft and contact shadows over the core's shadow maps, and the view of its atlases.
class ShadowModule final : public RenderModule
{
public:
    static constexpr StringView k_name = "shadow";
    using Provides                     = TypeList<ShadowRole>;

    void create_pipelines(PipelineContext& context) override;
    void configure(ViewRequest& request) override;
    void bind_unseen(ShaderBinder& binder) const override;
    void record(RecordPoint point, RecordContext& context) override;

private:
    SharedPtr<ComputePipelineEntry> m_contact;
    SharedPtr<ComputePipelineEntry> m_atlas_debug;
};

} // namespace Ignis
