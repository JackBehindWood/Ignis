#pragma once

#include "UI/Workspace/IPanel.h"
#include "Editing/SceneEditorContext.h"
#include "Assets/AssetDirectoryModel.h"
#include "Assets/EditorAssetFiles.h"
#include "Assets/Browser/AssetClipboard.h"
#include "Assets/Browser/AssetRename.h"
#include "Assets/Browser/BrowserParts.h"
#include "Assets/Browser/BrowserState.h"
#include "Assets/Browser/AssetSelection.h"

namespace Ignis
{

class AssetBrowserPanel : public IPanel
{
public:
    explicit AssetBrowserPanel(SceneEditorContext& context);
    ~AssetBrowserPanel();

    static constexpr PanelInfo k_info{5, "Asset Browser", PanelKind::Docked};
    void                       update(float ts) override;
    void                       draw() override;

    virtual ImGuiWindowFlags get_window_flags() const override
    {
        return ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse;
    }

private:
    static constexpr float k_thumbnail_size = 80.0f;

    SceneEditorContext& m_context;
    void                handle_keyboard_nav();
    void                register_actions();
    void                open_entry(const AssetDirectoryModel::Entry e);
    void                draw_directory_tree();
    void                draw_directory_tree_node(const Path& dir);
    void                draw_breadcrumb();
    void                draw_favorites_bar();
    void                draw_toolbar();
    void                draw_grid_view();
    void                draw_list_view();
    void                draw_entry(int32_t index, const AssetDirectoryModel::Entry& e);
    void                draw_drag_source(const AssetDirectoryModel::Entry& e);
    void                draw_entry_context_menu(const AssetDirectoryModel::Entry& e);
    void                draw_background_context_menu();
    void                begin_new_script(bool split);
    void                draw_add_tag_modal();
    void                draw_dependency_popup();
    void                draw_delete_confirm_modal();
    void                draw_paste_confirm_modal();
    void                apply_rename(const RenameOutcome& outcome);
    void                draw_hover_tooltip(const AssetDirectoryModel::Entry& e) const;
    void                draw_asset_status_badge(const AssetDirectoryModel::Entry& e) const;
    void                drop_into_dir(const AssetDragPayload* p, const Path& dest, bool is_copy);
    void                draw_background_drop_target();

    // ---- Extracted sub-systems ----
    AssetDirectoryModel m_model;
    EditorAssetFiles    m_files{m_model};
    AssetClipboard      m_clipboard;

    // ---- UI-local state ----
    NavRequest m_nav = NavRequest::None;

    AssetRename m_rename;

    AssetSelection m_selection;

    BrowserState m_state;
    // As last written, to notice changes from commands and undo.
    BrowserState m_saved_state;
    void         open_state(const Path& assets_root);
    void         store_state();

    RecentFiles m_recent;

    Path m_tag_target;
    char m_tag_buf[64]  = {};
    bool m_open_add_tag = false;

    bool m_open_dep_popup = false;
    Path m_dep_popup_target;

    bool m_open_delete_confirm = false;

    bool m_col_show_type  = true;
    bool m_col_show_size  = true;
    bool m_col_show_dirty = false;
    bool m_col_show_tags  = false;

    ReloadProgress m_reload;
};

} // namespace Ignis
