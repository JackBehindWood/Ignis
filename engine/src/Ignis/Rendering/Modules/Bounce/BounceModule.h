#pragma once

#include "Ignis/Rendering/Modules/RenderModule.h"
#include "Ignis/Rendering/Modules/Roles.h"
#include "Ignis/Rendering/Modules/Bounce/BouncePipelines.h"
#include "Ignis/Rendering/Modules/Bounce/BounceViewState.h"

namespace Ignis
{

// Light off other surfaces: occlusion, bounce and reflections.
class SceneView;

class BounceModule final : public RenderModule
{
public:
    static constexpr StringView k_name = "bounce";
    using Provides                     = TypeList<IndirectRole>;
    using After                        = TypeList<ShadowRole, ResolveRole>;

    void create_pipelines(PipelineContext& context) override;
    void bind_neutral(ShaderBinder& binder) const override;
    void bind_unseen(ShaderBinder& binder) const override;
    void configure(ViewRequest& request) override;
    void prepare(PrepareContext& context) override;
    void record(RecordPoint point, RecordContext& context) override;

    // The view's targets and histories.
    BounceViewState& view_state(SceneView& view) const;

private:
    BouncePipelines m_pipelines;
};

} // namespace Ignis
