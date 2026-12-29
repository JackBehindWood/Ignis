#include "edpch.h"

#ifdef ENGINE_IMGUI
#include "WorkspaceManager.h"
#include "Editing/WorkspaceRouting.h"

namespace Ignis
{

// TODO: remove hardcoded colours and style values and replace with theme system integration!
constexpr int32_t MIN_WORKSPACES_FOR_TABS = 2;

WorkspaceManager::WorkspaceManager(PanelRegistry& registry, PanelStates& panels, ShortcutRouter& shortcuts)
    : m_registry(registry),
      m_dock(registry),
      m_panels(panels),
      m_shortcuts(shortcuts)
{
}

void WorkspaceManager::register_workspace(UniquePtr<IWorkspace> ws)
{
    if (m_panel_instances.empty())
    {
        for (const PanelDescriptor& desc : m_registry.all())
        {
            m_panel_instances.push_back(m_registry.create(desc.info.id));
        }
    }
    m_workspaces.push_back(std::move(ws));
}

IWorkspace* WorkspaceManager::find(WorkspaceId id) const
{
    for (const auto& workspace : m_workspaces)
    {
        if (workspace->definition().id == id)
        {
            return workspace.get();
        }
    }
    return nullptr;
}

bool WorkspaceManager::shows(const WorkspaceDefinition& def, const IPanel& panel) const
{
    return panel.is_closeable() ||
           std::find(def.allowed_panels.begin(), def.allowed_panels.end(), panel.get_id()) != def.allowed_panels.end();
}

ImGuiID WorkspaceManager::dockspace_of(WorkspaceId id) const
{
    // The first keeps the name saved layouts know.
    return id == 1 ? ImGui::GetID("##MainDockspace") : ImGui::GetID(("##Dockspace" + std::to_string(id)).c_str());
}

void WorkspaceManager::register_theme(ThemeId id, ThemeApplyFn fn)
{
    m_themes.insert({id, fn});
}

void WorkspaceManager::activate(WorkspaceId id)
{
    m_pending_id = id;
}

void WorkspaceManager::update(Timestep ts)
{
    const IWorkspace* active = find(m_active_id);
    for (const auto& panel : m_panel_instances)
    {
        if (active && shows(active->definition(), *panel))
        {
            panel->update(ts.get_seconds());
        }
    }
}

void WorkspaceManager::render()
{
    for (const auto& panel : m_panel_instances)
    {
        if (m_panels.is_visible(panel->get_id()))
        {
            panel->render();
        }
    }
}

void WorkspaceManager::draw_imgui()
{
    InputSystem::set_block_game_input(ImGui::GetIO().WantCaptureKeyboard);
    m_shortcuts.reset_scopes();
    if (m_pending_id != m_active_id)
    {
        do_activate(m_pending_id);
    }

    IWorkspace* active = find(m_active_id);
    if (!active)
    {
        return;
    }

    IWorkspace&                active_ws  = *active;
    const WorkspaceDefinition& active_def = active_ws.definition();

    const ImGuiViewport* vp        = ImGui::GetMainViewport();
    ImVec2               host_pos  = vp->Pos;
    ImVec2               host_size = vp->Size;

    const bool show_tabs = m_workspaces.size() >= MIN_WORKSPACES_FOR_TABS;

    if (show_tabs)
    {
        float tab_bar_height = ImGui::GetFrameHeight();

        ImGui::SetNextWindowPos(host_pos);
        ImGui::SetNextWindowSize({host_size.x, tab_bar_height});
        ImGui::SetNextWindowViewport(vp->ID);

        ImGuiWindowFlags tab_host_flags = ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoTitleBar |
                                          ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize |
                                          ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBringToFrontOnFocus |
                                          ImGuiWindowFlags_NoNavFocus | ImGuiWindowFlags_NoScrollbar;

        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {0.0f, 0.0f});
        ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowMinSize, {0.0f, 0.0f});

        ImVec4 theme_bg    = ImGui::GetStyleColorVec4(ImGuiCol_WindowBg);
        ImVec4 header_tint = ImVec4(theme_bg.x * 0.7f, theme_bg.y * 0.7f, theme_bg.z * 0.7f, theme_bg.w);
        ImGui::PushStyleColor(ImGuiCol_WindowBg, header_tint);
        if (ImGui::Begin("##WorkspaceTabsHost", nullptr, tab_host_flags))
        {
            draw_workspace_tab_bar();
        }
        ImGui::End();

        ImGui::PopStyleColor(1);
        ImGui::PopStyleVar(4);

        host_pos.y += tab_bar_height;
        host_size.y -= tab_bar_height;
    }

    // Main Host Window Configuration
    ImGui::SetNextWindowPos(host_pos);
    ImGui::SetNextWindowSize(host_size);
    ImGui::SetNextWindowViewport(vp->ID);

    ImGuiWindowFlags host_flags = ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoTitleBar |
                                  ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                                  ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoNavFocus |
                                  ImGuiWindowFlags_MenuBar;

    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {0.0f, 0.0f});
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::Begin("##WorkspaceHost", nullptr, host_flags);
    ImGui::PopStyleVar(3);

    if (ImGui::BeginMenuBar())
    {
        active_ws.draw_menu_bar();
        ImGui::EndMenuBar();
    }

    // A dockspace that is not submitted loses its windows.
    for (const auto& workspace : m_workspaces)
    {
        const WorkspaceId id = workspace->definition().id;
        if (id != m_active_id && ImGui::DockBuilderGetNode(dockspace_of(id)))
        {
            ImGui::DockSpace(dockspace_of(id), {0.0f, 0.0f}, ImGuiDockNodeFlags_KeepAliveOnly);
        }
    }

    // Asked before DockSpace(), which makes an empty node. Every default layout is split.
    const ImGuiID        ds_id = dockspace_of(m_active_id);
    const ImGuiDockNode* saved = ImGui::DockBuilderGetNode(ds_id);
    m_layout_dirty |= !saved || !saved->IsSplitNode();
    ImGui::DockSpace(ds_id, {0.0f, 0.0f}, ImGuiDockNodeFlags_PassthruCentralNode);

    if (m_panels.take_layout_reset())
    {
        m_panels.reset(active_def.allowed_panels);
        m_layout_dirty = true;
    }

    if (const Optional<PanelId> focus = m_panels.take_focus())
    {
        Vector<WorkspacePanels> listed;
        for (const auto& workspace : m_workspaces)
        {
            listed.push_back({workspace->definition().id, workspace->definition().allowed_panels});
        }
        const WorkspaceId wanted = workspace_showing(listed, m_active_id, *focus);
        if (wanted != m_active_id)
        {
            activate(wanted);
        }
        else if (const PanelDescriptor* desc = m_registry.find(*focus))
        {
            // Brings a panel that is behind another tab to the front.
            ImGui::SetWindowFocus(panel_window_name(desc->info.title, m_active_id).c_str());
        }
    }

    if (m_layout_dirty)
    {
        m_dock.compile_layout(ds_id, m_active_id, active_def.default_layout, host_size);
        m_layout_dirty = false;
    }

    // TODO: style the panel title bars! Also find a way to have them stand more out from the menu bar when they are
    // docked at the top, as currently they blend together a bit too much.
    for (const auto& panel : m_panel_instances)
    {
        if (!shows(active_def, *panel) || !m_panels.is_open(panel->get_id()))
        {
            continue;
        }

        bool  open   = true;
        bool* p_open = panel->is_closeable() ? &open : nullptr;

        if (panel->is_popup())
        {
            const ImGuiViewport* main = ImGui::GetMainViewport();
            ImGui::SetNextWindowDockID(0, ImGuiCond_Appearing);
            ImGui::SetNextWindowPos(main->GetCenter(), ImGuiCond_Appearing, {0.5f, 0.5f});
            ImGui::SetNextWindowSize({main->Size.x * 0.5f, main->Size.y * 0.65f}, ImGuiCond_Appearing);
        }

        panel->push_window_style();
        m_panels.set_visible(panel->get_id(), ImGui::Begin(panel_window_name(panel->get_title(), m_active_id).c_str(),
                                                           p_open, panel->get_window_flags()));
        panel->draw();
        ImGui::End();
        panel->pop_window_style();

        if (p_open && !open)
        {
            m_panels.close(panel->get_id());
        }
    }

    ImGui::End();
}

bool WorkspaceManager::has_pending_resize()
{
    return std::any_of(m_panel_instances.begin(), m_panel_instances.end(),
                       [](const auto& panel) { return panel->has_pending_resize(); });
}

void WorkspaceManager::flush_resize()
{
    for (const auto& panel : m_panel_instances)
    {
        if (panel->has_pending_resize())
        {
            panel->flush_resize();
        }
    }
}

void WorkspaceManager::draw_workspace_tab_bar()
{
    ImGui::PushStyleColor(ImGuiCol_TabSelectedOverline, ImVec4(0.38f, 0.52f, 0.67f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_Tab, ImVec4(0.10f, 0.10f, 0.10f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_TabHovered, ImVec4(0.18f, 0.18f, 0.18f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_TabSelected, ImVec4(0.14f, 0.14f, 0.14f, 1.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_TabBarBorderSize, 1.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_TabBorderSize, 0.0f);

    const ImGuiTabBarFlags tab_flags = ImGuiTabBarFlags_DrawSelectedOverline | ImGuiTabBarFlags_NoTooltip;

    if (ImGui::BeginTabBar("##WorkspaceTabs", tab_flags))
    {
        for (const auto& ws : m_workspaces)
        {
            const WorkspaceId ws_id = ws->definition().id;
            // A switch asked for in code has to move the selection, or the old tab asks for itself again.
            const bool wanted = ws_id == m_pending_id && m_pending_id != m_active_id;
            if (ImGui::BeginTabItem(ws->definition().name, nullptr, wanted ? ImGuiTabItemFlags_SetSelected : 0))
            {
                if (ws_id != m_active_id && m_pending_id == m_active_id)
                {
                    activate(ws_id);
                }
                ImGui::EndTabItem();
            }
        }
        ImGui::EndTabBar();
    }

    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor(4);
}

void WorkspaceManager::apply_theme(ThemeId id)
{
    auto it = m_themes.find(id);
    if (it != m_themes.end())
    {
        it->second();
    }
}

void WorkspaceManager::do_activate(WorkspaceId id)
{
    const IWorkspace* workspace = find(id);
    if (!workspace)
    {
        return;
    }

    apply_theme(workspace->definition().theme_id);
    m_active_id = id;
    m_panels.reset(workspace->definition().allowed_panels);
}

} // namespace Ignis
#endif
