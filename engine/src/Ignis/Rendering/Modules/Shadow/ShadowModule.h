#pragma once

#include "Ignis/Rendering/Core/PipelineEntry.h"
#include "Ignis/Rendering/Modules/RenderModule.h"
#include "Ignis/Rendering/Modules/Roles.h"
#include "Ignis/Rendering/Modules/Shadow/Virtual/VirtualShadowPass.h"

namespace Ignis
{

inline constexpr uint32_t k_atlas_debug_mode = 27; // the shadow atlases
inline constexpr uint32_t k_page_debug_mode  = 33; // the pages of virtual shadows

// Soft and contact shadows over the core's shadow maps, and the view of its atlases.
class ShadowModule final : public RenderModule
{
public:
    static constexpr StringView k_name = "shadow";
    using Provides                     = TypeList<ShadowRole>;

    void                       create_pipelines(PipelineContext& context) override;
    std::span<const DebugView> debug_views() const override
    {
        static constexpr DebugView k_views[] = {{.mode = k_atlas_debug_mode}, {.mode = k_page_debug_mode}};
        return k_views;
    }
    void configure(ViewRequest& request) override;
    void bind_unseen(ShaderBinder& binder) const override;
    void bind_neutral(ShaderBinder& binder) const override;
    void record(RecordPoint point, RecordContext& context) override;

    // Read straight from the counters, so only for a caller that has waited for the GPU.
    VirtualShadowStats page_stats(SceneView& view) const;

private:
    SharedPtr<ComputePipelineEntry> m_contact;
    SharedPtr<ComputePipelineEntry> m_atlas_debug;
    SharedPtr<ComputePipelineEntry> m_page_debug;
    VirtualShadowPipelines          m_virtual;
};

} // namespace Ignis
