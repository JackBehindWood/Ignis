#pragma once

#include "Workspace/PanelId.h"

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

    // Called once per frame before draw(), driven by WorkspaceBase::update().
    virtual void update(float ts)
    {
    }

    virtual void draw() = 0;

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
