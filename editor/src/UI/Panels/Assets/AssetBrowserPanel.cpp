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

AssetBrowserPanel::AssetBrowserPanel(SceneEditorContext& context)
    : m_context(context)
{
    m_files.on_moved = [this](const Path& from, const Path& to) { follow_move(m_state, from, to); };
    register_actions();
}

AssetBrowserPanel::~AssetBrowserPanel()
{
    store_state();
    m_context.actions.remove(this);
    m_model.shutdown();
}

void AssetBrowserPanel::register_actions()
{
    const auto add =
        [this](const char* name, const char* label, KeyChord chord, Function<void()> run, Function<bool()> enabled = {})
    {
        m_context.actions.add(this, {.name          = name,
                                     .label         = label,
                                     .scope         = ActionScope::AssetBrowser,
                                     .default_chord = chord,
                                     .run           = std::move(run),
                                     .enabled       = std::move(enabled)});
    };
    const auto has_selection = [this] { return !m_selection.empty(); };

    add(
        "AssetBrowser.Copy", "Copy", {Key::C, Modifier::Super}, [this] { m_clipboard.copy(m_selection.paths()); },
        has_selection);
    add(
        "AssetBrowser.Cut", "Cut", {Key::X, Modifier::Super}, [this] { m_clipboard.cut(m_selection.paths()); },
        has_selection);
    add(
        "AssetBrowser.Paste", "Paste", {Key::V, Modifier::Super},
        [this] { m_clipboard.paste_into(m_model.current_dir(), m_context.dispatcher, m_files); },
        [this] { return m_clipboard.has_content(); });
    add("AssetBrowser.Delete", "Delete", {Key::Delete}, [this] { m_open_delete_confirm = true; }, has_selection);

    add("AssetBrowser.SelectLeft", "Select Left", {Key::Left}, [this] { m_nav = NavRequest::Left; });
    add("AssetBrowser.SelectRight", "Select Right", {Key::Right}, [this] { m_nav = NavRequest::Right; });
    add("AssetBrowser.SelectUp", "Select Up", {Key::Up}, [this] { m_nav = NavRequest::Up; });
    add("AssetBrowser.SelectDown", "Select Down", {Key::Down}, [this] { m_nav = NavRequest::Down; });
    add("AssetBrowser.Open", "Open", {Key::Enter}, [this] { m_nav = NavRequest::Activate; }, has_selection);
}

void AssetBrowserPanel::update(float ts)
{
    auto& pm = ProjectManager::get();
    if (pm.is_open())
    {
        if (m_reload.tick(EditorAssetManager::get().get_active_count()))
        {
            m_model.refresh();
        }

        auto& desc     = pm.descriptor();
        Path  new_root = desc.root / desc.asset_source_dir;
        if (new_root != m_model.assets_root())
        {
            store_state();
            m_model.shutdown();
            m_model.init(new_root);
            open_state(new_root);
            m_selection.clear();
        }
        else
        {
            m_model.tick(ts);
            m_selection.prune(m_model.entries());
        }

        store_state();

        EditorResourceCache::get().tick_thumbnails();
    }
    else if (!m_model.assets_root().empty())
    {
        store_state();
        m_model.shutdown();
        m_clipboard.clear();
        m_selection.clear();
        m_rename.cancel();
    }
}

void AssetBrowserPanel::open_state(const Path& assets_root)
{
    m_state       = load_browser_state(assets_root.parent_path() / ".ignis" / "asset_browser.yaml", assets_root);
    m_saved_state = m_state;
}

void AssetBrowserPanel::store_state()
{
    const Path& root = m_model.assets_root();
    if (!root.empty() && m_state != m_saved_state)
    {
        save_browser_state(root.parent_path() / ".ignis" / "asset_browser.yaml", root, m_state);
        m_saved_state = m_state;
    }
}

void AssetBrowserPanel::draw()
{
#ifdef ENGINE_IMGUI
    if (m_model.current_dir().empty())
    {
        ImGui::TextDisabled("No project open.");
        return;
    }

    apply_rename(m_rename.leave_folder(m_model.current_dir()));

    draw_breadcrumb();
    draw_favorites_bar();
    draw_toolbar();

    draw_paste_confirm_modal();

    if (m_open_delete_confirm)
    {
        ImGui::OpenPopup("##delete_confirm");
        m_open_delete_confirm = false;
    }
    draw_delete_confirm_modal();

    const bool focused = ImGui::IsWindowFocused(ImGuiFocusedFlags_ChildWindows);
    m_context.shortcuts.set_active(ActionScope::AssetBrowser, focused);
    if (focused)
    {
        handle_keyboard_nav();
    }

    ImGui::Separator();

    constexpr float k_strip_h = 20.0f;
    float           content_h = ImGui::GetContentRegionAvail().y;
    float           table_h   = content_h - (m_reload.running() ? k_strip_h : 0.0f);

    constexpr ImGuiTableFlags k_split_flags = ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_SizingFixedFit;
    if (ImGui::BeginTable("##browser_split_layout", 2, k_split_flags, {0.0f, table_h}))
    {
        ImGui::TableSetupColumn("##tree", ImGuiTableColumnFlags_WidthFixed, 180.0f);
        ImGui::TableSetupColumn("##content", ImGuiTableColumnFlags_WidthStretch);

        ImGui::TableNextRow();
        ImGui::TableSetColumnIndex(0);
        ImGui::BeginChild("##tree_scroll", {0.0f, content_h}, false, ImGuiWindowFlags_HorizontalScrollbar);
        draw_directory_tree();
        ImGui::EndChild();

        ImGui::TableSetColumnIndex(1);
        ImGui::BeginChild("##content_scroll", {0.0f, content_h}, ImGuiChildFlags_None);
        if (m_state.grid_view)
        {
            draw_grid_view();
        }
        else
        {
            draw_list_view();
        }
        draw_background_context_menu();
        draw_background_drop_target();
        ImGui::EndChild();

        ImGui::EndTable();
    }

    if (m_reload.running())
    {
        const float progress = m_reload.fraction(EditorAssetManager::get().get_active_count());
        ImGui::Separator();
        ImGui::ProgressBar(progress, ImVec2(-1.0f, 6.0f));
    }

    if (m_open_add_tag)
    {
        ImGui::OpenPopup("##add_tag");
        m_open_add_tag = false;
    }
    draw_add_tag_modal();

    if (m_open_dep_popup)
    {
        ImGui::OpenPopup("##dep_view");
        m_open_dep_popup = false;
    }
    draw_dependency_popup();
#endif
}

void AssetBrowserPanel::draw_breadcrumb()
{
#ifdef ENGINE_IMGUI
    bool back_disabled = !m_model.can_go_back();
    if (back_disabled)
    {
        ImGui::BeginDisabled();
    }
    if (ImGui::SmallButton("<"))
    {
        m_model.navigate_back();
    }
    if (back_disabled)
    {
        ImGui::EndDisabled();
    }

    ImGui::SameLine();

    bool fwd_disabled = !m_model.can_go_forward();
    if (fwd_disabled)
    {
        ImGui::BeginDisabled();
    }
    if (ImGui::SmallButton(">"))
    {
        m_model.navigate_forward();
    }
    if (fwd_disabled)
    {
        ImGui::EndDisabled();
    }

    ImGui::SameLine();

    Path rel;
    {
        std::error_code ec;
        rel = Filesystem::relative(m_model.current_dir(), m_model.assets_root(), ec);
        if (ec)
        {
            rel = m_model.current_dir().filename();
        }
    }

    Path accumulated = m_model.assets_root();
    if (ImGui::SmallButton("Assets"))
    {
        m_model.navigate_to(m_model.assets_root());
    }

    for (const auto& seg : rel)
    {
        String seg_str = seg.string();
        if (seg_str == ".")
        {
            continue;
        }
        accumulated /= seg;
        ImGui::SameLine(0, 2);
        ImGui::TextDisabled("/");
        ImGui::SameLine(0, 2);
        Path nav_target = accumulated;
        if (ImGui::SmallButton(seg_str.c_str()))
        {
            m_model.navigate_to(nav_target);
        }
    }
#endif
}

void AssetBrowserPanel::draw_favorites_bar()
{
#ifdef ENGINE_IMGUI
    if (m_state.favorites.empty() && m_recent.paths().empty())
    {
        return;
    }

    if (!m_state.favorites.empty())
    {
        ImGui::TextDisabled("Favs:");
        for (int32_t i = 0; i < (int32_t)m_state.favorites.size(); i++)
        {
            ImGui::SameLine();
            ImGui::PushID(i);
            String name = m_state.favorites[i].filename().string();
            if (ImGui::SmallButton(name.c_str()))
            {
                m_model.navigate_to(m_state.favorites[i]);
            }
            if (ImGui::IsItemHovered())
            {
                ImGui::SetTooltip("%s", m_state.favorites[i].string().c_str());
            }
            ImGui::PopID();
        }
        ImGui::NewLine();
    }

    if (!m_recent.paths().empty())
    {
        ImGui::TextDisabled("Recents:");
        for (int32_t i = 0; i < (int32_t)m_recent.paths().size(); i++)
        {
            ImGui::SameLine();
            ImGui::PushID(1000 + i);
            String name = m_recent.paths()[i].filename().string();
            if (ImGui::SmallButton(name.c_str()))
            {
                Path parent = m_recent.paths()[i].parent_path();
                if (parent != m_model.current_dir())
                {
                    m_model.navigate_to(parent);
                }
                for (const auto& entry : m_model.entries())
                {
                    if (entry.path == m_recent.paths()[i])
                    {
                        m_selection.set(entry.path);
                        break;
                    }
                }
            }
            if (ImGui::IsItemHovered())
            {
                ImGui::SetTooltip("%s", m_recent.paths()[i].string().c_str());
            }
            ImGui::PopID();
        }
        ImGui::NewLine();
    }
#endif
}

void AssetBrowserPanel::draw_toolbar()
{
#ifdef ENGINE_IMGUI
    float avail    = ImGui::GetContentRegionAvail().x;
    float toggle_w = 60.0f;
    float reload_w = 60.0f;
    float search_w = avail - toggle_w - reload_w - 24.0f;

    ImGui::SetNextItemWidth(search_w > 80.0f ? search_w : 80.0f);
    if (ImGui::InputText("##search", m_model.search_buf_mutable(), 256, ImGuiInputTextFlags_AutoSelectAll))
    {
        m_model.set_search(m_model.search_buf_mutable());
    }

    ImGui::SameLine();
    ImGui::BeginDisabled(m_reload.running());
    if (ImGui::SmallButton("Reload"))
    {
        m_context.actions.run(EditorActions::k_reload_assets);
        m_reload.start();
    }
    ImGui::EndDisabled();

    ImGui::SameLine();
    if (ImGui::SmallButton(m_state.grid_view ? "List" : "Grid"))
    {
        m_state.grid_view = !m_state.grid_view;
    }
#endif
}

// By value: navigating rebuilds the entries the argument may come from.
void AssetBrowserPanel::open_entry(const AssetDirectoryModel::Entry e)
{
    if (e.is_dir)
    {
        m_model.navigate_to(e.path);
        return;
    }
    m_recent.push(e.path);
    if (const auto& open = m_context.kinds.of(e.kind).open)
    {
        open(e.path);
    }
}

void AssetBrowserPanel::handle_keyboard_nav()
{
#ifdef ENGINE_IMGUI
    const NavRequest nav     = std::exchange(m_nav, NavRequest::None);
    int32_t          columns = 1;
    if (m_state.grid_view)
    {
        columns = std::max(static_cast<int32_t>(ImGui::GetContentRegionAvail().x / (k_thumbnail_size + 8.0f)), 1);
    }
    const auto& entries = m_model.entries();
    if (const auto next =
            nav_target(nav, m_selection.anchor(), static_cast<int32_t>(entries.size()), columns, m_state.grid_view))
    {
        m_selection.select_single(*next, entries);
    }

    if (nav == NavRequest::Activate && m_selection.paths().size() == 1)
    {
        for (const auto& e : m_model.entries())
        {
            if (e.path == m_selection.paths()[0])
            {
                open_entry(e);
                break;
            }
        }
    }
#endif
}

void AssetBrowserPanel::drop_into_dir(const AssetDragPayload* p, const Path& dest, bool is_copy)
{
    const Vector<Path> srcs = drop_sources(*p, m_model.assets_root(), dest);

    if (srcs.empty())
    {
        return;
    }

    m_clipboard.transfer(srcs, dest, !is_copy, m_context.dispatcher, m_files);
}

void AssetBrowserPanel::draw_background_drop_target()
{
#ifdef ENGINE_IMGUI
    if (!ImGui::GetDragDropPayload() || ImGui::IsAnyItemHovered())
    {
        return;
    }

    if (auto target = ImExt::DragDrop::WindowTarget<AssetDragPayload>("current folder"))
    {
        if (const auto* p = target.accept())
        {
            drop_into_dir(p, m_model.current_dir(), target.is_copy());
        }
    }
#endif
}

void AssetBrowserPanel::begin_new_script(bool split)
{
    const Path file = ScriptManager::get().create_script(m_model.current_dir(), split);
    if (file.empty())
    {
        return;
    }
    m_rename.begin_script(file);
    m_model.refresh();
}

void AssetBrowserPanel::apply_rename(const RenameOutcome& outcome)
{
    switch (outcome.kind)
    {
        case RenameOutcome::Kind::FinishScript:
            ScriptManager::get().finish_script(outcome.path, outcome.name);
            m_model.refresh();
            break;
        case RenameOutcome::Kind::Rename:
            m_context.dispatcher.commit(create_unique<RenameAssetCmd>(m_files, outcome.path, outcome.target));
            break;
        case RenameOutcome::Kind::None:
            break;
    }
}

} // namespace Ignis
