#pragma once

#include "UI/Workspace/IPanel.h"
#include "Editing/SceneEditorContext.h"
#include <Ignis/Scene/FlyCamera.h>
#include <Ignis/Math/Transform.h>
#include <Ignis/UI/RenderExtent.h>

namespace Ignis
{

class ViewportPanel : public IPanel
{
public:
    static constexpr PanelInfo k_info{2, "Viewport", PanelKind::Docked};

    explicit ViewportPanel(SceneEditorContext& context);

    void update(float ts) override;
    void draw() override;

    bool has_pending_resize() const override
    {
        return m_resize_pending;
    }
    void flush_resize() override;

    void             push_window_style() override;
    void             pop_window_style() override;
    ImGuiWindowFlags get_window_flags() const override;

private:
    SceneEditorContext& m_context;
    FlyCamera           m_fly_camera;
    bool                m_hovered        = false;
    bool                m_resize_pending = false;

    // Targets are in display pixels; the image is laid out in ImGui points.
    RenderExtent m_extent;
    RenderExtent m_pending_extent;
    float        m_pixel_scale         = 1.0f;
    float        m_pending_pixel_scale = 1.0f;

    // Orient widget snap state (set in draw(), consumed in update())
    int   m_orient_clicked    = -1;
    float m_snap_t            = 1.0f; // 1.0 = no active snap
    float m_snap_yaw_start    = 0.0f;
    float m_snap_yaw_target   = 0.0f;
    float m_snap_pitch_start  = 0.0f;
    float m_snap_pitch_target = 0.0f;

    Optional<String> m_gizmo_before;
    bool             m_gizmo_was_active = false;
};

} // namespace Ignis
