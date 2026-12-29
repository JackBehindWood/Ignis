#pragma once

#include "Editing/PanelId.h"

namespace Ignis
{

// A panel declares `static constexpr PanelInfo k_info` and is added with PanelRegistry::add<T>().
class IPanel
{
public:
    virtual ~IPanel() = default;

    PanelId get_id() const
    {
        return m_info.id;
    }
    const char* get_title() const
    {
        return m_info.title;
    }
    bool is_closeable() const
    {
        return m_info.kind != PanelKind::Docked;
    }
    bool is_popup() const
    {
        return m_info.kind == PanelKind::Popup;
    }

    // Called once per frame before draw(), while the active workspace shows the panel.
    virtual void update(float ts)
    {
    }

    virtual void draw() = 0;

    // GPU work for what draw() shows, recorded inside the frame.
    virtual void render()
    {
    }

    virtual bool has_pending_resize() const
    {
        return false;
    }
    virtual void flush_resize()
    {
    }

    // Called by WorkspaceManager immediately before/after ImGui::Begin() for
    // this panel's window. Override to push per-window style vars.
    virtual void push_window_style()
    {
    }
    virtual void pop_window_style()
    {
    }

    virtual ImGuiWindowFlags get_window_flags() const
    {
        return ImGuiWindowFlags_NoCollapse;
    }

private:
    friend class PanelRegistry;
    PanelInfo m_info{};
};

} // namespace Ignis
