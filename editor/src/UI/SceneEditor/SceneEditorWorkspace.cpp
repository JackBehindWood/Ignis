#include "edpch.h"
#include "SceneEditorWorkspace.h"

#include "Actions/EditorActions.h"
#include "UI/Menus/ActionMenu.h"
#include "UI/Panels/Scene/SceneTreePanel.h"
#include "UI/Panels/Diagnostics/ConsolePanel.h"
#include "UI/Panels/Scene/ViewportPanel.h"
#include "UI/Panels/Inspector/PropertyPanel.h"
#include "UI/Panels/AssetBrowser/AssetBrowserPanel.h"

#include "Project/ProjectManager.h"
#include "Scripting/ScriptManager.h"

namespace Ignis
{

namespace
{

static constexpr WorkspaceId k_workspace_id = 1;
} // namespace

SceneEditorWorkspace::SceneEditorWorkspace(SceneEditorContext& context, PanelRegistry& registry)
    : m_data(context)
{
    m_def = make_definition(registry);

    m_registry = &registry;
    for (const PanelDescriptor& desc : registry.all())
    {
        m_panels.push_back(registry.create(desc.info.id));
    }
}

WorkspaceDefinition SceneEditorWorkspace::make_definition(PanelRegistry&)
{
    WorkspaceDefinition def;
    def.id                      = k_workspace_id;
    def.version                 = 1;
    def.name                    = "Scene Editor";
    def.allowed_panels          = {SceneTreePanel::k_info.id, ViewportPanel::k_info.id, ConsolePanel::k_info.id,
                                   PropertyPanel::k_info.id, AssetBrowserPanel::k_info.id};
    def.policies.allow_closing  = false;
    def.policies.allow_floating = false;
    def.theme_id                = 0;

    // root (split Left 0.20)
    //   child_a → leaf [SceneTree]
    //   child_b (split Right 0.25)
    //     child_a → leaf [Properties]
    //     child_b (split Down 0.25)
    //       child_a → leaf [Console]
    //       child_b → leaf [Viewport]

    auto center_bottom       = create_unique<LayoutNode>();
    center_bottom->split_dir = SplitDir::Down;
    center_bottom->ratio     = 0.25f;
    center_bottom->child_a   = create_unique<LayoutNode>();
    center_bottom->child_a->panel_ids.push_back(ConsolePanel::k_info.id);
    center_bottom->child_a->panel_ids.push_back(AssetBrowserPanel::k_info.id);
    center_bottom->child_b = create_unique<LayoutNode>();
    center_bottom->child_b->panel_ids.push_back(ViewportPanel::k_info.id);
    center_bottom->child_b->hide_tab_bar = true;

    auto right_split       = create_unique<LayoutNode>();
    right_split->split_dir = SplitDir::Right;
    right_split->ratio     = 0.25f;
    right_split->child_a   = create_unique<LayoutNode>();
    right_split->child_a->panel_ids.push_back(PropertyPanel::k_info.id);
    right_split->child_b = std::move(center_bottom);

    auto scene_tree_leaf = create_unique<LayoutNode>();
    scene_tree_leaf->panel_ids.push_back(SceneTreePanel::k_info.id);

    def.default_layout.split_dir = SplitDir::Left;
    def.default_layout.ratio     = 0.20f;
    def.default_layout.child_a   = std::move(scene_tree_leaf);
    def.default_layout.child_b   = std::move(right_split);

    return def;
}

void SceneEditorWorkspace::draw_compile_screen()
{
#ifdef ENGINE_IMGUI
    // Only a build that Play is waiting for blocks the editor.
    const bool waiting = m_data.sim_state != SimulationState::Stopped && ScriptManager::get().is_building();
    if (waiting && !ImGui::IsPopupOpen("##compiling"))
    {
        ImGui::OpenPopup("##compiling");
    }
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Always, {0.5f, 0.5f});
    if (!ImGui::BeginPopupModal("##compiling", nullptr,
                                ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoTitleBar))
    {
        return;
    }
    ImGui::TextUnformatted("Compiling scripts...");
    ImGui::ProgressBar(-1.0f * static_cast<float>(ImGui::GetTime()), {320.0f, 0.0f}, "");
    if (ImGui::Button("Cancel"))
    {
        m_data.sim_state = SimulationState::Stopped;
    }
    if (!waiting)
    {
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
#endif
}

void SceneEditorWorkspace::draw_menu_bar()
{
#ifdef ENGINE_IMGUI
    using namespace EditorActions;
    const auto item = [this](ActionID id) { action_menu_item(m_data.actions, id); };

    if (ImGui::BeginMenu("File"))
    {
        item(k_new_scene);
        ImGui::Separator();
        item(k_load_project);
        item(k_save_project);
        ImGui::Separator();
        item(k_save_scene);
        item(k_save_scene_as);
        item(k_load_scene);
        ImGui::Separator();
        item(k_exit);
        ImGui::EndMenu();
    }

    if (ImGui::BeginMenu("Edit"))
    {
        item(k_undo);
        item(k_redo);
        ImGui::EndMenu();
    }

    if (ImGui::BeginMenu("Scripts"))
    {
        item(k_recompile);
        const String& status = ScriptManager::get().status();
        if (!status.empty())
        {
            ImGui::Separator();
            ImGui::TextDisabled("%s", status.c_str());
        }
        ImGui::EndMenu();
    }

    draw_compile_screen();

    if (ImGui::BeginMenu("Create"))
    {
        item(k_create_empty);
        item(k_create_sky);
        ImGui::Separator();
        item(k_create_cube);
        item(k_create_sphere);
        item(k_create_plane);
        item(k_create_pyramid);
        ImGui::EndMenu();
    }

    if (ImGui::BeginMenu("Window"))
    {
        for (const bool popups : {false, true})
        {
            for (const PanelDescriptor& desc : m_registry->all())
            {
                if ((desc.info.kind == PanelKind::Popup) != popups)
                {
                    continue;
                }
                const String label = popups ? String(desc.info.title) + "..." : String(desc.info.title);
                // A docked panel cannot be closed, so there is only something to do while another tab hides it.
                const bool enabled = desc.info.kind != PanelKind::Docked || !m_data.panels.is_visible(desc.info.id);
                if (ImGui::MenuItem(label.c_str(), nullptr, false, enabled))
                {
                    m_data.panels.open(desc.info.id);
                }
            }
            ImGui::Separator();
        }
        if (ImGui::MenuItem("Reset Layout"))
        {
            m_data.panels.request_layout_reset();
        }
        ImGui::EndMenu();
    }

    if (ImGui::BeginMenu("View"))
    {
        for (const char* name : k_debug_view_names)
        {
            item(action_id(name));
        }
        ImGui::EndMenu();
    }
#endif
}

bool SceneEditorWorkspace::has_pending_resize() const
{
    for (const auto& p : m_panels)
    {
        if (p->has_pending_resize())
        {
            return true;
        }
    }
    return false;
}

void SceneEditorWorkspace::flush_resize()
{
    for (auto& p : m_panels)
    {
        if (p->has_pending_resize())
        {
            p->flush_resize();
        }
    }
}

} // namespace Ignis
