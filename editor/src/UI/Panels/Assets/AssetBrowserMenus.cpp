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
#include "UI/ImExt/Widgets.h"
#endif

namespace Ignis
{

namespace
{

constexpr ActionID k_paste = action_id("AssetBrowser.Paste");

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
        ImGui::TextUnformatted("Overwrite the existing items, or keep both under a new name?");
        ImGui::Separator();

        if (ImExt::DialogButton("Overwrite", ImExt::ButtonKind::Danger))
        {
            m_clipboard.overwrite_pending(m_context.dispatcher, m_files);
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImExt::DialogButton("Keep both", ImExt::ButtonKind::Secondary))
        {
            m_clipboard.keep_both_pending(m_context.dispatcher, m_files);
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImExt::DialogButton("Cancel", ImExt::ButtonKind::Secondary))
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

        if (ImExt::DialogButton("Delete", ImExt::ButtonKind::Danger))
        {
            Path trash = m_model.assets_root().parent_path() / ".ignis_trash";
            m_context.dispatcher.commit(create_unique<DeleteAssetsCmd>(m_files, m_selection.paths(), trash));
            m_selection.clear();
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImExt::DialogButton("Cancel", ImExt::ButtonKind::Secondary))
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
    if (e.is_dir || m_context.kinds.of(e.kind).open)
    {
        if (ImGui::MenuItem("Open"))
        {
            open_entry(e);
        }
        ImGui::Separator();
    }
    const char* kind_menu = asset_kind_info(e.kind).menu;
    if (m_context.menus.find(kind_menu))
    {
        draw_menu(m_context.menus, m_context.actions, kind_menu);
        ImGui::Separator();
    }
    if (ImGui::MenuItem("Rename"))
    {
        m_rename.begin(e.path, e.display_name);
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
    if (ImGui::MenuItem("Show in Finder"))
    {
        Shell::reveal_in_file_manager(e.path.parent_path());
    }
#endif
}

void AssetBrowserPanel::draw_background_context_menu()
{
#ifdef ENGINE_IMGUI
    if (ImGui::BeginPopupContextWindow("##bg_ctx", ImGuiPopupFlags_MouseButtonRight | ImGuiPopupFlags_NoOpenOverItems))
    {
        if (ImGui::MenuItem("Create Folder"))
        {
            m_open_new_folder = true;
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
#endif
}

void AssetBrowserPanel::draw_new_folder_modal()
{
#ifdef ENGINE_IMGUI
    if (std::exchange(m_open_new_folder, false))
    {
        m_folder_buf[0] = '\0';
        ImGui::OpenPopup("##new_folder");
    }
    ImVec2 center = ImGui::GetMainViewport()->GetCenter();
    ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, {0.5f, 0.5f});
    if (ImGui::BeginPopupModal("##new_folder", nullptr,
                               ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoTitleBar))
    {
        ImGui::TextUnformatted("Folder name:");
        ImGui::SetNextItemWidth(200.0f);
        bool confirm = ImGui::InputText("##foldername", m_folder_buf, sizeof(m_folder_buf),
                                        ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll);
        ImGui::SameLine();
        confirm |= ImExt::DialogButton("Create", ImExt::ButtonKind::Primary);
        if (confirm && m_folder_buf[0] != '\0')
        {
            Path new_dir = m_model.current_dir() / m_folder_buf;
            m_context.dispatcher.commit(create_unique<CreateFolderCmd>(m_files, new_dir));
            m_folder_buf[0] = '\0';
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImExt::DialogButton("Cancel", ImExt::ButtonKind::Secondary))
        {
            m_folder_buf[0] = '\0';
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

} // namespace Ignis
