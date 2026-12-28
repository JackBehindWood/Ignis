#pragma once

#include "IWorkspaceData.h"

namespace Ignis
{

using PanelId = uint32_t;

enum class PanelKind : uint8_t
{
    Docked,    // part of the dock layout, always open
    Closeable, // docked, opened and closed on demand
    Popup      // floating, closed until opened from the Window menu
};

struct PanelInfo
{
    PanelId     id;
    const char* title; // the string passed to ImGui::Begin()
    PanelKind   kind;
};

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
    // ctx may be null for context-free panels.
    virtual void update(float ts, IWorkspaceData* ctx)
    {
    }

    // ctx is null for context-free panels (ConsolePanel, ProfilerPanel, etc.).
    // Context-needing panels static_cast to their concrete IWorkspaceData subtype.
    virtual void draw(IWorkspaceData* ctx) = 0;

    virtual bool has_pending_resize() const
    {
        return false;
    }
    virtual void flush_resize(IWorkspaceData* ctx)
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
