#pragma once

#ifdef ENGINE_IMGUI
#include <Ignis/UI/IImGuiDrawable.h>
#include "IWorkspace.h"
#include "UI/Workspace/DockManager.h"
#include "Commands/ShortcutRouter.h"
#include "Commands/ShortcutRouter.h"
#include "Editing/PanelStates.h"

namespace Ignis
{

class WorkspaceManager : public IImGuiDrawable
{
public:
    using ThemeApplyFn = void (*)();

    WorkspaceManager(PanelRegistry& registry, PanelStates& panels, ShortcutRouter& shortcuts);

    void register_workspace(UniquePtr<IWorkspace> ws);
    void register_theme(ThemeId id, ThemeApplyFn fn);

    // Deferred — transition executes at the top of the next draw_imgui() call.
    void activate(WorkspaceId id);

    // Dispatches to the active workspace's update(), which ticks all panels.
    void update(Timestep ts);

    // IImGuiDrawable
    void draw_imgui() override;
    bool has_pending_resize() override;
    void flush_resize() override;

private:
    void draw_workspace_tab_bar();
    void apply_theme(ThemeId id);
    void do_activate(WorkspaceId id);

    PanelRegistry&  m_registry;
    DockManager     m_dock;
    PanelStates&    m_panels;
    ShortcutRouter& m_shortcuts;

    UnorderedMap<WorkspaceId, UniquePtr<IWorkspace>> m_workspaces;
    UnorderedMap<ThemeId, ThemeApplyFn>              m_themes;

    WorkspaceId m_active_id    = 0;
    WorkspaceId m_pending_id   = 0;
    bool        m_layout_dirty = true;
};

} // namespace Ignis
#endif
