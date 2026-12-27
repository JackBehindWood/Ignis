#pragma once

#include "IPanel.h"
#include <Ignis/Rendering/FrameUniformAllocator.h>
#include <Ignis/Rendering/GRI/GRIResource.h>
#include <Ignis/Rendering/RenderTexture2D.h>

namespace Ignis
{

class IBLStudioPanel : public IPanel
{
public:
    PanelId     get_id() const override;
    const char* get_title() const override
    {
        return "IBL Studio";
    }
    void update(float ts, IWorkspaceData* ctx) override;
    void draw(IWorkspaceData* ctx) override;
    bool is_closeable() const override
    {
        return true;
    }
    bool is_popup() const override
    {
        return true;
    }

private:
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
