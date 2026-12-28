#include "Assets/EditorAssetManager.h"
#include "edpch.h"
#include "Project/ScriptManager.h"
#include <Ignis/Core/Shell.h>
#include "AssetBrowserPanel.h"
#include "Commands/EditorActions.h"
#include "UI/ImExt/ActionMenu.h"
#include "Project/ProjectManager.h"
#include "Assets/Browser/AssetFileCommands.h"
#include "Assets/Browser/AssetDrag.h"
#include <Ignis/Core/Shell.h>
#include <Ignis/Core/KeyCodes.h>

#ifdef ENGINE_IMGUI
#include "UI/ImExt/ImExt.h"
#endif

namespace Ignis
{

namespace
{

constexpr ActionID k_paste = action_id("AssetBrowser.Paste");

Vector<Path> get_asset_dependencies(const Path&)
{
    return {};
}
Vector<Path> get_asset_references(const Path&)
{
    return {};
}

} // namespace

void AssetBrowserPanel::draw_paste_confirm_modal()
{
#ifdef ENGINE_IMGUI
    if (m_clipboard.take_confirm_request())
    {
        ImGui::OpenPopup("##paste_confirm");
    }

    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, {0.5f, 0.5f});
    if (ImGui::BeginPopupModal("##paste_confirm", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
    {
        ImGui::TextUnformatted("One or more files already exist in the target folder.");
        ImGui::TextUnformatted("Do you want to completely overwrite the existing items?");
        ImGui::Separator();

        if (ImGui::Button("Overwrite", {120.0f, 0.0f}))
        {
            m_clipboard.overwrite_pending(m_context.dispatcher, m_files);
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel", {120.0f, 0.0f}))
        {
            m_clipboard.cancel_pending();
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
#endif
}

void AssetBrowserPanel::draw_delete_confirm_modal()
{
#ifdef ENGINE_IMGUI
    ImVec2 center = ImGui::GetMainViewport()->GetCenter();
    ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, {0.5f, 0.5f});

    if (ImGui::BeginPopupModal("##delete_confirm", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
    {
        ImGui::Text("Delete %d item(s)?", (int32_t)m_selection.paths().size());
        ImGui::TextDisabled("Files move to .ignis_trash/ — restore via undo.");
        ImGui::Separator();

        if (ImGui::Button("Delete", {120.0f, 0.0f}))
        {
            Path trash = m_model.assets_root().parent_path() / ".ignis_trash";
            m_context.dispatcher.commit(create_unique<DeleteAssetsCmd>(m_files, m_selection.paths(), trash));
            m_selection.clear();
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel", {120.0f, 0.0f}))
        {
            ImGui::CloseCurrentPopup();
        }

        ImGui::EndPopup();
    }
#endif
}

void AssetBrowserPanel::draw_entry_context_menu(const AssetDirectoryModel::Entry& e)
{
#ifdef ENGINE_IMGUI
    const char* kind_menu = asset_kind_info(e.kind).menu;
    if (m_context.menus.find(kind_menu))
    {
        draw_menu(m_context.menus, m_context.actions, kind_menu);
        ImGui::Separator();
    }
    if (ImGui::MenuItem("Rename"))
    {
        m_rename.begin(e.path, e.display_name);
        ImGui::SetKeyboardFocusHere(-1);
    }
    draw_menu(m_context.menus, m_context.actions, "Asset/Context");
    const FixedInputString<32> paste_keys = chord_label(m_context.actions.chord(*m_context.actions.find(k_paste)));
    if (ImGui::MenuItem("Paste", paste_keys.empty() ? nullptr : paste_keys.c_str(), false,
                        e.is_dir && m_clipboard.has_content()))
    {
        m_clipboard.paste_into(e.path, m_context.dispatcher, m_files);
    }

    ImGui::Separator();
    auto fav_it = std::find(m_state.favorites.begin(), m_state.favorites.end(), e.path);
    if (fav_it != m_state.favorites.end())
    {
        if (ImGui::MenuItem("Unpin from Favorites"))
        {
            m_context.dispatcher.commit(create_unique<UnpinFavoriteCmd>(&m_state.favorites, e.path));
        }
    }
    else
    {
        if (ImGui::MenuItem("Pin to Favorites"))
        {
            m_context.dispatcher.commit(create_unique<PinFavoriteCmd>(&m_state.favorites, e.path));
        }
    }

    ImGui::Separator();
    if (ImGui::MenuItem("Add Tag..."))
    {
        m_tag_target   = e.path;
        m_tag_buf[0]   = '\0';
        m_open_add_tag = true;
    }

    auto tag_it = m_state.tags.find(e.path.string());
    if (tag_it != m_state.tags.end() && !tag_it->second.empty())
    {
        ImGui::TextDisabled("Tags:");
        for (int32_t i = 0; i < (int32_t)tag_it->second.size(); i++)
        {
            ImGui::PushID(i);
            String label = tag_it->second[i] + " [x]";
            if (ImGui::MenuItem(label.c_str()))
            {
                String removed_tag = tag_it->second[i];
                m_context.dispatcher.commit(create_unique<RemoveTagCmd>(&m_state.tags, e.path.string(), removed_tag));
                ImGui::PopID();
                break;
            }
            ImGui::PopID();
        }
    }

    ImGui::Separator();
    if (ImGui::MenuItem("Show Dependencies..."))
    {
        m_dep_popup_target = e.path;
        m_open_dep_popup   = true;
    }
    if (ImGui::MenuItem("Show in Finder"))
    {
        Shell::reveal_in_file_manager(e.path.parent_path());
    }
#endif
}

void AssetBrowserPanel::draw_background_context_menu()
{
#ifdef ENGINE_IMGUI
    static char s_new_folder_buf[256] = {};

    if (ImGui::BeginPopupContextWindow("##bg_ctx", ImGuiPopupFlags_MouseButtonRight | ImGuiPopupFlags_NoOpenOverItems))
    {
        if (ImGui::MenuItem("Create Folder"))
        {
            s_new_folder_buf[0] = '\0';
            ImGui::OpenPopup("##new_folder");
        }
        if (ImGui::MenuItem("New Script"))
        {
            begin_new_script(false);
        }
        if (ImGui::MenuItem("New Script (.h + .cpp)"))
        {
            begin_new_script(true);
        }
        if (m_clipboard.has_content())
        {
            action_menu_item(m_context.actions, k_paste);
        }
        ImGui::EndPopup();
    }

    ImVec2 center = ImGui::GetMainViewport()->GetCenter();
    ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, {0.5f, 0.5f});
    if (ImGui::BeginPopupModal("##new_folder", nullptr,
                               ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoTitleBar))
    {
        ImGui::TextUnformatted("Folder name:");
        ImGui::SetNextItemWidth(200.0f);
        bool confirm = ImGui::InputText("##foldername", s_new_folder_buf, sizeof(s_new_folder_buf),
                                        ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll);
        ImGui::SameLine();
        confirm |= ImGui::Button("Create");
        if (confirm && s_new_folder_buf[0] != '\0')
        {
            Path new_dir = m_model.current_dir() / s_new_folder_buf;
            m_context.dispatcher.commit(create_unique<CreateFolderCmd>(m_files, new_dir));
            s_new_folder_buf[0] = '\0';
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel"))
        {
            s_new_folder_buf[0] = '\0';
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
#endif
}

void AssetBrowserPanel::draw_add_tag_modal()
{
#ifdef ENGINE_IMGUI
    if (!ImGui::BeginPopup("##add_tag"))
    {
        return;
    }

    ImGui::TextUnformatted("Tag name:");
    ImGui::SetNextItemWidth(150.0f);
    bool confirm = ImGui::InputText("##tagname", m_tag_buf, sizeof(m_tag_buf),
                                    ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll);
    ImGui::SameLine();
    confirm |= ImGui::Button("Add");
    if (confirm && m_tag_buf[0] != '\0')
    {
        m_context.dispatcher.commit(create_unique<AddTagCmd>(&m_state.tags, m_tag_target.string(), String(m_tag_buf)));
        m_tag_buf[0] = '\0';
        ImGui::CloseCurrentPopup();
    }
    ImGui::SameLine();
    if (ImGui::Button("Cancel"))
    {
        ImGui::CloseCurrentPopup();
    }

    ImGui::EndPopup();
#endif
}

void AssetBrowserPanel::draw_dependency_popup()
{
#ifdef ENGINE_IMGUI
    ImVec2 center = ImGui::GetMainViewport()->GetCenter();
    ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, {0.5f, 0.5f});
    ImGui::SetNextWindowSize({520.0f, 360.0f}, ImGuiCond_Appearing);
    if (!ImGui::BeginPopupModal("##dep_view", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize))
    {
        return;
    }

    ImGui::TextUnformatted(m_dep_popup_target.filename().string().c_str());
    ImGui::Separator();

    Vector<Path> refs = get_asset_references(m_dep_popup_target);
    Vector<Path> deps = get_asset_dependencies(m_dep_popup_target);

    float close_h = ImGui::GetFrameHeightWithSpacing() + ImGui::GetStyle().ItemSpacing.y;
    float list_h  = ImGui::GetContentRegionAvail().y - close_h;
    float half_w  = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) * 0.5f;

    auto draw_path_list = [&](const Vector<Path>& paths, const char* child_id)
    {
        ImGui::BeginChild(child_id, {half_w, list_h}, true);
        if (paths.empty())
        {
            ImGui::TextDisabled("None");
        }
        else
        {
            for (int32_t i = 0; i < (int32_t)paths.size(); i++)
            {
                ImGui::PushID(i);
                String name = paths[i].filename().string();
                if (ImGui::Selectable(name.c_str(), false, ImGuiSelectableFlags_AllowDoubleClick) &&
                    ImGui::IsMouseDoubleClicked(0))
                {
                    ImGui::CloseCurrentPopup();
                    m_model.navigate_to(paths[i].parent_path());
                    m_selection.set(paths[i]);
                }
                if (ImGui::IsItemHovered())
                {
                    ImGui::SetTooltip("%s", paths[i].string().c_str());
                }
                ImGui::PopID();
            }
        }
        ImGui::EndChild();
    };

    ImGui::BeginGroup();
    ImGui::TextDisabled("References  (%d)", (int32_t)refs.size());
    draw_path_list(refs, "##dep_refs");
    ImGui::EndGroup();

    ImGui::SameLine();

    ImGui::BeginGroup();
    ImGui::TextDisabled("Dependencies  (%d)", (int32_t)deps.size());
    draw_path_list(deps, "##dep_deps");
    ImGui::EndGroup();

    if (ImGui::Button("Close"))
    {
        ImGui::CloseCurrentPopup();
    }

    ImGui::EndPopup();
#endif
}

} // namespace Ignis
