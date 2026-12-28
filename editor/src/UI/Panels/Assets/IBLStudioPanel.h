#pragma once

#include "UI/Workspace/IPanel.h"
#include "Editing/SceneEditorContext.h"
#include <Ignis/Rendering/Core/FrameUniformAllocator.h>
#include <Ignis/Rendering/GRI/GRIResource.h>
#include <Ignis/Rendering/Resources/RenderTexture2D.h>

namespace Ignis
{

class IBLStudioPanel : public IPanel
{
public:
    explicit IBLStudioPanel(SceneEditorContext& context)
        : m_context(context)
    {
    }

    static constexpr PanelInfo k_info{6, "IBL Studio", PanelKind::Popup};
    void                       update(float ts) override;
    void                       draw() override;

private:
    SceneEditorContext& m_context;
    enum class BakeState
    {
        Idle,
        Baking,
        Done,
        Failed
    };

    struct PreviewState
    {
        SharedPtr<RenderTexture2D> cube;
        float                      mip                                   = 0.0f;
        float                      exposure                              = 0.0f;
        bool                       operator==(const PreviewState&) const = default;
    };

    void draw_preview();

    int                     m_view     = 0;
    float                   m_mip      = 0.0f;
    float                   m_exposure = 1.0f;
    PreviewState            m_drawn;
    SharedPtr<GRITexture2D> m_preview;
    FrameUniformAllocator   m_uniforms;

    char      m_hdr_path[512] = {};
    BakeState m_state         = BakeState::Idle;
    String    m_status        = "Idle";
    bool      m_pending_bake  = false;
};

} // namespace Ignis
