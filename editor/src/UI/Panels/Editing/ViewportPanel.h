#pragma once

#include "UI/Workspace/IPanel.h"
#include "Editing/LightHandles.h"
#include "Editing/SceneEditorContext.h"
#include "Editing/ViewportLogic.h"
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
    // A left click meant for the scene, not for closing a popup.
    bool scene_click() const;
    // Runs and draws the selected light's handles; true when one has the mouse.
    bool light_handle_input(float arrow_length, ImVec2 vp_min, ImVec2 vp_size);

    SceneEditorContext& m_context;
    FlyCamera           m_fly_camera;
    bool                m_hovered        = false;
    bool                m_no_play_camera = false;
    bool                m_resize_pending = false;

    // Targets are in display pixels; the image is laid out in ImGui points.
    RenderExtent m_extent;
    RenderExtent m_pending_extent;
    float        m_pixel_scale         = 1.0f;
    float        m_pending_pixel_scale = 1.0f;

    // Orient widget snap state (set in draw(), consumed in update())
    int        m_orient_clicked = -1;
    CameraSnap m_snap;
    UUID       m_view_source{};

    LightHandleDrag  m_handle_drag;
    Optional<String> m_gizmo_before;
    bool             m_gizmo_was_active = false;
};

} // namespace Ignis
