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

void AssetBrowserPanel::draw_grid_view()
{
#ifdef ENGINE_IMGUI
    const float pad     = 8.0f;
    const float cell_w  = k_thumbnail_size + pad;
    const float cell_h  = k_thumbnail_size + ImGui::GetTextLineHeightWithSpacing() + pad;
    const float avail_w = ImGui::GetContentRegionAvail().x;

    int32_t cols = (int32_t)(avail_w / cell_w);
    if (cols < 1)
    {
        cols = 1;
    }

    int32_t n    = static_cast<int32_t>(m_model.entries().size());
    int32_t rows = (n + cols - 1) / cols;

    ImGuiListClipper clipper;
    clipper.Begin(rows, cell_h);
    while (clipper.Step())
    {
        for (int32_t row = clipper.DisplayStart; row < clipper.DisplayEnd; row++)
        {
            for (int32_t col = 0; col < cols; col++)
            {
                int32_t fi = row * cols + col;
                if (fi >= n)
                {
                    break;
                }
                if (col > 0)
                {
                    ImGui::SameLine();
                }
                // Opening a folder or pasting rebuilds the entries under this loop.
                if (fi >= static_cast<int32_t>(m_model.entries().size()))
                {
                    break;
                }
                const AssetDirectoryModel::Entry entry = m_model.entries()[fi];
                ImGui::PushID(fi);
                draw_entry(fi, entry);
                ImGui::PopID();
            }
        }
    }
    clipper.End();
#endif
}

void AssetBrowserPanel::draw_list_view()
{
#ifdef ENGINE_IMGUI
    int32_t col_count = 1;
    if (m_col_show_type)
    {
        col_count++;
    }
    if (m_col_show_size)
    {
        col_count++;
    }
    if (m_col_show_dirty)
    {
        col_count++;
    }
    if (m_col_show_tags)
    {
        col_count++;
    }

    constexpr ImGuiTableFlags k_flags =
        ImGuiTableFlags_ScrollY | ImGuiTableFlags_Resizable | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_RowBg;

    if (!ImGui::BeginTable("##assets", col_count, k_flags))
    {
        return;
    }

    ImGui::TableSetupScrollFreeze(0, 1);
    ImGui::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthStretch);
    if (m_col_show_type)
    {
        ImGui::TableSetupColumn("Type", ImGuiTableColumnFlags_WidthFixed, 42.0f);
    }
    if (m_col_show_size)
    {
        ImGui::TableSetupColumn("Size", ImGuiTableColumnFlags_WidthFixed, 72.0f);
    }
    if (m_col_show_dirty)
    {
        ImGui::TableSetupColumn("State", ImGuiTableColumnFlags_WidthFixed, 48.0f);
    }
    if (m_col_show_tags)
    {
        ImGui::TableSetupColumn("Tags", ImGuiTableColumnFlags_WidthStretch);
    }
    ImGui::TableHeadersRow();

    float header_y0 = ImGui::GetItemRectMin().y;
    float header_y1 = ImGui::GetItemRectMax().y;
    if (ImGui::IsMouseReleased(ImGuiMouseButton_Right) && ImGui::IsWindowHovered())
    {
        float my = ImGui::GetMousePos().y;
        if (my >= header_y0 && my <= header_y1)
        {
            ImGui::OpenPopup("##col_cfg");
        }
    }
    if (ImGui::BeginPopup("##col_cfg"))
    {
        ImGui::MenuItem("Type", nullptr, &m_col_show_type);
        ImGui::MenuItem("Size", nullptr, &m_col_show_size);
        ImGui::MenuItem("Dirty State", nullptr, &m_col_show_dirty);
        ImGui::MenuItem("Tags", nullptr, &m_col_show_tags);
        ImGui::EndPopup();
    }

    const auto&      entries = m_model.entries();
    ImGuiListClipper clipper;
    clipper.Begin(static_cast<int32_t>(entries.size()));
    while (clipper.Step())
    {
        for (int32_t i = clipper.DisplayStart; i < clipper.DisplayEnd; i++)
        {
            if (i >= static_cast<int32_t>(entries.size()))
            {
                break;
            }
            const AssetDirectoryModel::Entry de = entries[i];
            ImGui::PushID(i);
            ImGui::TableNextRow();

            int32_t col = 0;
            ImGui::TableSetColumnIndex(col++);
            draw_entry(i, de);

            if (m_col_show_type)
            {
                ImGui::TableSetColumnIndex(col++);
                ImGui::TextUnformatted(asset_kind_info(de.kind).label);
            }
            if (m_col_show_size)
            {
                ImGui::TableSetColumnIndex(col++);
                if (de.is_dir)
                {
                    ImGui::TextDisabled("--");
                }
                else
                {
                    ImGui::Text("%.1f KB", (double)de.file_size / 1024.0);
                }
            }
            if (m_col_show_dirty)
            {
                ImGui::TableSetColumnIndex(col++);
                if (de.status_missing)
                {
                    ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(220, 70, 70, 255));
                    ImGui::TextUnformatted("!");
                    ImGui::PopStyleColor();
                }
            }
            if (m_col_show_tags)
            {
                ImGui::TableSetColumnIndex(col++);
                auto tag_it = m_state.tags.find(de.path.string());
                if (tag_it != m_state.tags.end() && !tag_it->second.empty())
                {
                    String tags_line;
                    for (const auto& t : tag_it->second)
                    {
                        tags_line += (tags_line.empty() ? "#" : " #") + t;
                    }
                    ImGui::TextDisabled("%s", tags_line.c_str());
                }
            }

            ImGui::PopID();
        }
    }
    clipper.End();
    ImGui::EndTable();
#endif
}

void AssetBrowserPanel::draw_entry(int32_t fi, const AssetDirectoryModel::Entry& e)
{
#ifdef ENGINE_IMGUI
    bool selected = m_selection.contains(e.path);

    if (m_state.grid_view)
    {
        if (selected)
        {
            ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
        }

        bool renaming = m_rename.is_renaming(e.path);

        if (renaming)
        {
            ImGui::BeginGroup();
            GRITexture2D* icon = e.is_dir ? EditorResourceCache::get().get_folder_icon()
                                          : EditorResourceCache::get().get_type_icon(e.kind);
            if (icon)
            {
                ImGui::Image(reinterpret_cast<ImTextureID>(icon->get_native_handle()),
                             {k_thumbnail_size, k_thumbnail_size});
            }
            ImGui::SetNextItemWidth(k_thumbnail_size);
            if (m_rename.take_focus())
            {
                ImGui::SetKeyboardFocusHere();
            }
            if (ImGui::InputText("##rename", m_rename.buffer(), AssetRename::k_buffer_size,
                                 ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll))
            {
                apply_rename(m_rename.commit());
            }
            if (ImGui::IsItemDeactivated() && !ImGui::IsItemActive())
            {
                apply_rename(m_rename.commit());
            }
            ImGui::EndGroup();
        }
        else
        {
            ImGui::PushID(e.path.string().c_str());
            ImGui::BeginGroup();

            bool clicked = false;
            if (e.is_dir)
            {
                GRITexture2D* icon   = EditorResourceCache::get().get_folder_icon();
                ImTextureID   tex_id = icon ? reinterpret_cast<ImTextureID>(icon->get_native_handle()) : ImTextureID{};
                ImVec2        btn_sz = {k_thumbnail_size, k_thumbnail_size};
                clicked = tex_id ? ImGui::ImageButton("#i", tex_id, btn_sz) : ImGui::Button("[DIR]", btn_sz);
            }
            else
            {
                const ImVec2 btn_sz{k_thumbnail_size, k_thumbnail_size};
                bool         is_thumbable =
                    (e.kind == AssetKind::Texture || e.kind == AssetKind::Mesh || e.kind == AssetKind::Material) &&
                    !e.status_missing;
                if (is_thumbable)
                {
                    auto tr = EditorResourceCache::get().request_thumbnail(e.path, e.kind);
                    if (tr.ready)
                    {
                        clicked = ImGui::ImageButton("#t", reinterpret_cast<ImTextureID>(tr.tex_id), btn_sz,
                                                     {tr.uv0[0], tr.uv0[1]}, {tr.uv1[0], tr.uv1[1]});
                    }
                    else
                    {
                        GRITexture2D* ph  = EditorResourceCache::get().get_type_icon(e.kind);
                        ImTextureID ph_id = ph ? reinterpret_cast<ImTextureID>(ph->get_native_handle()) : ImTextureID{};
                        clicked =
                            ph_id ? ImGui::ImageButton("#i", ph_id, btn_sz)
                                  : ImGui::Button((String("[") + asset_kind_info(e.kind).label + "]").c_str(), btn_sz);
                    }
                }
                else
                {
                    GRITexture2D* icon = EditorResourceCache::get().get_type_icon(e.kind);
                    ImTextureID   icon_id =
                        icon ? reinterpret_cast<ImTextureID>(icon->get_native_handle()) : ImTextureID{};
                    clicked = icon_id
                                  ? ImGui::ImageButton("#i", icon_id, btn_sz)
                                  : ImGui::Button((String("[") + asset_kind_info(e.kind).label + "]").c_str(), btn_sz);
                }
            }

            ImVec2 btn_rmin      = ImGui::GetItemRectMin();
            ImVec2 btn_rmax      = ImGui::GetItemRectMax();
            bool   right_clicked = ImGui::IsItemClicked(ImGuiMouseButton_Right);

            if (clicked || right_clicked)
            {
                ImGuiIO& io = ImGui::GetIO();
                if (io.KeySuper || io.KeyCtrl)
                {
                    m_selection.toggle(e.path);
                }
                else if (io.KeyShift && m_selection.anchor() >= 0)
                {
                    m_selection.select_range(m_selection.anchor(), fi, m_model.entries());
                }
                else if (!right_clicked || !m_selection.contains(e.path))
                {
                    m_selection.select_single(fi, m_model.entries());
                }
            }

            if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(0))
            {
                open_entry(e);
            }

            draw_drag_source(e);

            if (e.is_dir)
            {
                if (auto target = ImExt::DragDrop::Target<AssetDragPayload>())
                {
                    if (target.peek())
                    {
                        target.draw_operation_feedback(btn_rmin, btn_rmax);
                        ImGui::SetTooltip("%s into \"%s\"", target.is_copy() ? "Copy" : "Move", e.display_name.c_str());
                    }
                    if (const auto* p = target.accept())
                    {
                        drop_into_dir(p, e.path, target.is_copy());
                    }
                }
            }

            ImGui::OpenPopupOnItemClick("##entry_ctx", ImGuiPopupFlags_MouseButtonRight);

            String truncated = e.display_name;
            if (truncated.size() > 12)
            {
                truncated = truncated.substr(0, 11) + "~";
            }
            ImGui::TextUnformatted(truncated.c_str());

            ImGui::EndGroup();

            if (ImGui::BeginPopup("##entry_ctx"))
            {
                draw_entry_context_menu(e);
                ImGui::EndPopup();
            }

            ImGui::PopID();
            draw_asset_status_badge(e);
            if (ImGui::IsItemHovered())
            {
                draw_hover_tooltip(e);
            }
        }

        if (selected)
        {
            ImGui::PopStyleColor();
        }
    }
    else
    {
        bool renaming    = m_rename.is_renaming(e.path);
        bool clicked     = ImGui::Selectable(renaming ? "##sel" : e.display_name.c_str(), selected,
                                             ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowOverlap);
        bool sel_hovered = !renaming && ImGui::IsItemHovered();
        draw_asset_status_badge(e);

        if (renaming)
        {
            ImGui::SameLine();
            ImGui::SetNextItemWidth(-1.0f);
            if (m_rename.take_focus())
            {
                ImGui::SetKeyboardFocusHere();
            }
            if (ImGui::InputText("##rename", m_rename.buffer(), AssetRename::k_buffer_size,
                                 ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll))
            {
                apply_rename(m_rename.commit());
            }
            if (ImGui::IsItemDeactivated() && !ImGui::IsItemActive())
            {
                apply_rename(m_rename.commit());
            }
        }

        bool right_clicked = !renaming && ImGui::IsItemClicked(ImGuiMouseButton_Right);

        if (clicked || right_clicked)
        {
            ImGuiIO& io = ImGui::GetIO();
            if (io.KeySuper || io.KeyCtrl)
            {
                m_selection.toggle(e.path);
            }
            else if (io.KeyShift && m_selection.anchor() >= 0)
            {
                m_selection.select_range(m_selection.anchor(), fi, m_model.entries());
            }
            else if (!right_clicked || !m_selection.contains(e.path))
            {
                m_selection.select_single(fi, m_model.entries());
            }
        }

        if (sel_hovered && ImGui::IsMouseDoubleClicked(0))
        {
            open_entry(e);
        }

        if (!renaming)
        {
            draw_drag_source(e);
        }

        if (!renaming && e.is_dir)
        {
            if (auto target = ImExt::DragDrop::Target<AssetDragPayload>())
            {
                if (target.peek())
                {
                    target.draw_operation_feedback(ImGui::GetItemRectMin(), ImGui::GetItemRectMax(), 2.f);
                    ImGui::SetTooltip("%s into \"%s\"", target.is_copy() ? "Copy" : "Move", e.display_name.c_str());
                }
                if (const auto* p = target.accept())
                {
                    drop_into_dir(p, e.path, target.is_copy());
                }
            }
        }

        if (!m_rename.is_renaming(e.path))
        {
            ImGui::OpenPopupOnItemClick("##entry_ctx", ImGuiPopupFlags_MouseButtonRight);
        }

        if (sel_hovered)
        {
            draw_hover_tooltip(e);
        }
    }

    if (ImGui::BeginPopup("##entry_ctx"))
    {
        draw_entry_context_menu(e);
        ImGui::EndPopup();
    }
#endif
}

void AssetBrowserPanel::draw_drag_source(const AssetDirectoryModel::Entry& e)
{
#ifdef ENGINE_IMGUI
    if (auto src = ImExt::DragDrop::Source<AssetDragPayload>())
    {
        const AssetDragPayload payload = build_drag_payload(
            m_model.assets_root(), m_selection.contains(e.path) ? m_selection.paths() : Vector<Path>{e.path});
        src.set_payload(payload);
        if (payload.count <= 1)
        {
            ImGui::Text("%s  [%s]", e.display_name.c_str(), asset_kind_info(e.kind).label);
            return;
        }
        const DragCounts counts = count_drag_kinds(payload);
        const auto       line   = [](int32_t count, const char* label)
        {
            if (count)
            {
                ImGui::Text("%d %s", count, label);
            }
        };
        line(counts.mesh, "Mesh");
        line(counts.texture, "Texture");
        line(counts.material, "Material");
        line(counts.other, "Other");
    }
#endif
}

void AssetBrowserPanel::draw_asset_status_badge(const AssetDirectoryModel::Entry& e) const
{
#ifdef ENGINE_IMGUI
    if (!e.status_missing)
    {
        return;
    }

    ImVec2 rmin = ImGui::GetItemRectMin();
    ImVec2 rmax = ImGui::GetItemRectMax();
    ImGui::GetWindowDrawList()->AddCircleFilled({rmax.x - 6.0f, rmin.y + 6.0f}, 4.0f, IM_COL32(220, 70, 70, 230));
#endif
}

void AssetBrowserPanel::draw_hover_tooltip(const AssetDirectoryModel::Entry& e) const
{
#ifdef ENGINE_IMGUI
    ImGui::BeginTooltip();

    auto draw_preview = [&](const ImVec2& sz)
    {
        auto tr = EditorResourceCache::get().request_thumbnail(e.path, e.kind);
        if (tr.ready)
        {
            ImGui::Image(reinterpret_cast<ImTextureID>(tr.tex_id), sz, {tr.uv0[0], tr.uv0[1]}, {tr.uv1[0], tr.uv1[1]});
        }
        else
        {
            GRITexture2D* ph = EditorResourceCache::get().get_type_icon(e.kind);
            if (ph)
            {
                ImGui::Image(reinterpret_cast<ImTextureID>(ph->get_native_handle()), sz);
            }
        }
    };

    constexpr ImVec2 k_prev_sz = {80.0f, 80.0f};

    if (e.kind == AssetKind::Texture || e.kind == AssetKind::Mesh || e.kind == AssetKind::Material)
    {
        draw_preview(k_prev_sz);
        ImGui::Separator();
    }

    if (e.kind == AssetKind::Scene)
    {
        ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(100, 180, 255, 255));
        ImGui::TextUnformatted("Scene");
        ImGui::PopStyleColor();
    }
    else if (e.kind == AssetKind::Shader)
    {
        ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(180, 130, 255, 255));
        ImGui::TextUnformatted("Shader");
        ImGui::PopStyleColor();
    }
    else if (e.kind == AssetKind::Mesh)
    {
        ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(100, 220, 130, 255));
        ImGui::TextUnformatted("Mesh");
        ImGui::PopStyleColor();
    }
    else if (e.kind == AssetKind::Material)
    {
        ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(255, 180, 80, 255));
        ImGui::TextUnformatted("Material");
        ImGui::PopStyleColor();
    }
    else if (e.is_dir)
    {
        ImGui::TextUnformatted(e.display_name.c_str());
        ImGui::Separator();
        ImGui::TextDisabled("Directory");
        ImGui::EndTooltip();
        return;
    }

    ImGui::TextUnformatted(e.display_name.c_str());
    if (e.kind == AssetKind::Texture)
    {
        ImGui::TextDisabled("Dimensions:  ? x ?");
    }
    ImGui::TextDisabled("Size:  %.1f KB", (double)e.file_size / 1024.0);

    auto tag_it = m_state.tags.find(e.path.string());
    if (tag_it != m_state.tags.end() && !tag_it->second.empty())
    {
        ImGui::Separator();
        String tags_line;
        for (const auto& t : tag_it->second)
        {
            tags_line += (tags_line.empty() ? "#" : "  #") + t;
        }
        ImGui::TextDisabled("%s", tags_line.c_str());
    }

    if (e.status_missing)
    {
        ImGui::Separator();
        ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(220, 70, 70, 255));
        ImGui::TextUnformatted("! Missing from disk");
        ImGui::PopStyleColor();
    }

    ImGui::EndTooltip();
#endif
}

} // namespace Ignis
