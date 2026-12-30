#pragma once

#include "Ignis/Rendering/Modules/RenderModule.h"
#include "Ignis/Rendering/Modules/Roles.h"
#include "Ignis/Rendering/Modules/Bounce/BouncePipelines.h"
#include "Ignis/Rendering/Modules/Bounce/BounceViewState.h"

namespace Ignis
{

// Light off other surfaces: occlusion, bounce and reflections.
class SceneView;

// The screen effects' results: occlusion, bent normal, bounce, reflections, confidence, history length, and normals and
// roughness.
inline constexpr uint32_t k_first_screen_debug_mode = 19;
inline constexpr uint32_t k_last_screen_debug_mode  = 25;

// 1 to 7, in the order above, or 0.
inline uint32_t screen_debug_mode(uint32_t debug_mode)
{
    return debug_mode >= k_first_screen_debug_mode && debug_mode <= k_last_screen_debug_mode
               ? debug_mode - k_first_screen_debug_mode + 1
               : 0;
}

class BounceModule final : public RenderModule
{
public:
    static constexpr StringView k_name = "bounce";
    using Provides                     = TypeList<IndirectRole>;
    using After                        = TypeList<ShadowRole, ResolveRole>;

    void                       create_pipelines(PipelineContext& context) override;
    std::span<const DebugView> debug_views() const override
    {
        static constexpr DebugView k_views[] = {
            {.mode = 19, .over_resolved = true}, {.mode = 20, .over_resolved = true},
            {.mode = 21, .over_resolved = true}, {.mode = 22, .over_resolved = true},
            {.mode = 23, .over_resolved = true}, {.mode = 24, .over_resolved = true},
            {.mode = 25, .over_resolved = true}};
        return k_views;
    }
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
