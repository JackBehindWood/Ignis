#pragma once

#include "Ignis/Rendering/Modules/RenderModule.h"
#include "Ignis/Rendering/Modules/Roles.h"
#include "Ignis/Rendering/Modules/Bounce/BouncePipelines.h"

namespace Ignis
{

// Light off other surfaces: occlusion, bounce and reflections.
class BounceModule final : public RenderModule
{
public:
    static constexpr StringView k_name = "bounce";
    using Provides                     = TypeList<IndirectRole>;
    using After                        = TypeList<ShadowRole, ResolveRole>;

    void create_pipelines(PipelineContext& context) override;
    void record(RecordPoint point, RecordContext& context) override;

private:
    BouncePipelines m_pipelines;
};

} // namespace Ignis
