#pragma once

#ifdef ENGINE_IMGUI
#include <Ignis/UI/IImGuiDrawable.h>
#include "IWorkspace.h"
#include "UI/Workspace/DockManager.h"
#include "Commands/ShortcutRouter.h"
#include "Commands/ShortcutRouter.h"
#include "Editing/PanelStates.h"
#include "Editing/WorkspaceRouting.h"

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

    void update(Timestep ts);
    // Inside the frame, for the panels that are seen.
    void render();

    // IImGuiDrawable
    void draw_imgui() override;
    bool has_pending_resize() override;
    void flush_resize() override;

private:
    void draw_workspace_tab_bar();
    void apply_theme(ThemeId id);
    void do_activate(WorkspaceId id);
    // Docked panels belong to the workspaces that list them; the others can be opened anywhere.
    bool        shows(const WorkspaceDefinition& def, const IPanel& panel) const;
    IWorkspace* find(WorkspaceId id) const;
    ImGuiID     dockspace_of(WorkspaceId id) const;

    PanelRegistry&  m_registry;
    DockManager     m_dock;
    PanelStates&    m_panels;
    ShortcutRouter& m_shortcuts;

    // In the order their tabs are drawn.
    Vector<UniquePtr<IWorkspace>> m_workspaces;
    // One instance of each, whichever workspaces show it.
    Vector<UniquePtr<IPanel>>           m_panel_instances;
    UnorderedMap<ThemeId, ThemeApplyFn> m_themes;

    WorkspaceTabs m_tabs;
    WorkspaceId   m_active_id    = 0;
    WorkspaceId   m_pending_id   = 0;
    bool          m_layout_dirty = false;
};

} // namespace Ignis
#endif
