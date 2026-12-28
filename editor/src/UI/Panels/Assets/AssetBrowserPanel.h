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
    void                draw_tree_marker(AssetKind kind) const;
    void                draw_toolbar();
    void                draw_filter_bar();
    void                draw_grid_view();
    void                draw_list_view();
    void                draw_tile(int32_t index, const AssetDirectoryModel::Entry& e, ImVec2 size);
    void                draw_row(int32_t index, const AssetDirectoryModel::Entry& e);
    void                draw_preview(const AssetDirectoryModel::Entry& e, ImVec2 min, ImVec2 max) const;
    void                draw_rename_field();
    void                handle_entry_item(const AssetDirectoryModel::Entry& e);
    void                apply_selection(const ImGuiMultiSelectIO& io);
    String              tag_line(const Path& path) const;
    void                draw_drag_source(const Path& path, AssetKind kind, const String& name);
    // A click that ended without becoming a drag or opening the node.
    static bool tree_item_clicked();
    void        reveal(const Path& path);
    void        draw_link_menu(const Path& path, bool favorite);
    void        draw_entry_context_menu(const AssetDirectoryModel::Entry& e);
    void        draw_background_context_menu();
    void        begin_new_script(bool split);
    void        draw_new_folder_modal();
    void        draw_add_tag_modal();
    void        draw_delete_confirm_modal();
    void        draw_paste_confirm_modal();
    void        apply_rename(const RenameOutcome& outcome);
    void        draw_hover_tooltip(const AssetDirectoryModel::Entry& e);
    void        drop_into_dir(const AssetDragPayload* p, const Path& dest, bool is_copy);
    void        draw_background_drop_target();

    static ImU32 kind_colour(AssetKind kind);

    // ---- Extracted sub-systems ----
    AssetDirectoryModel m_model;
    EditorAssetFiles    m_files{m_model};
    AssetClipboard      m_clipboard;

    // ---- UI-local state ----
    NavRequest m_nav = NavRequest::None;
    // Of the grid as last drawn; the arrow keys move by it.
    int32_t m_grid_columns = 1;
    // An entry to bring into view the next time the entries are drawn.
    Path m_scroll_to;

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

    bool m_open_delete_confirm = false;

    bool m_open_new_folder = false;
    char m_folder_buf[256] = {};

    // Size of the last image asked about.
    Path m_image_path;
    int  m_image_width  = 0;
    int  m_image_height = 0;

    bool m_col_show_type  = true;
    bool m_col_show_size  = true;
    bool m_col_show_dirty = false;
    bool m_col_show_tags  = false;

    ReloadProgress m_reload;
};

} // namespace Ignis
