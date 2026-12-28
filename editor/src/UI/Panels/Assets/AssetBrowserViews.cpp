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
#include <stb/stb_image.h>
#endif

namespace Ignis
{

void AssetBrowserPanel::apply_selection(const ImGuiMultiSelectIO& io)
{
    for (const ImGuiSelectionRequest& request : io.Requests)
    {
        if (request.Type == ImGuiSelectionRequestType_SetAll)
        {
            request.Selected ? m_selection.select_all(m_model.entries()) : m_selection.clear();
        }
        else
        {
            const auto first = static_cast<int32_t>(request.RangeFirstItem);
            const auto last  = static_cast<int32_t>(request.RangeLastItem);
            const bool down  = request.RangeDirection >= 0;
            m_selection.set_range(down ? first : last, down ? last : first, request.Selected, m_model.entries());
        }
    }
}

void AssetBrowserPanel::draw_grid_view()
{
#ifdef ENGINE_IMGUI
    constexpr float k_pad  = 8.0f;
    const float     cell_w = k_thumbnail_size + k_pad;
    const float     cell_h = k_thumbnail_size + 2.0f * ImGui::GetTextLineHeight() + k_pad;
    const int32_t   cols   = grid_columns(ImGui::GetContentRegionAvail().x, cell_w, k_pad);
    m_grid_columns         = cols;
    const int32_t n        = static_cast<int32_t>(m_model.entries().size());

    ImGuiMultiSelectIO* io =
        ImGui::BeginMultiSelect(ImGuiMultiSelectFlags_ClearOnEscape | ImGuiMultiSelectFlags_ClearOnClickVoid |
                                    ImGuiMultiSelectFlags_BoxSelect2d,
                                static_cast<int>(m_selection.paths().size()), n);
    apply_selection(*io);

    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {k_pad, k_pad});
    ImGuiListClipper clipper;
    clipper.Begin((n + cols - 1) / cols, cell_h + k_pad);
    if (io->RangeSrcItem != -1)
    {
        clipper.IncludeItemByIndex(static_cast<int>(io->RangeSrcItem) / cols);
    }
    if (const auto target = entry_index(m_model.entries(), m_scroll_to))
    {
        clipper.IncludeItemByIndex(*target / cols);
    }
    while (clipper.Step())
    {
        for (int32_t row = clipper.DisplayStart; row < clipper.DisplayEnd; row++)
        {
            for (int32_t col = 0; col < cols; col++)
            {
                const int32_t fi = row * cols + col;
                // Opening a folder or pasting rebuilds the entries under this loop.
                if (fi >= static_cast<int32_t>(m_model.entries().size()))
                {
                    break;
                }
                if (col > 0)
                {
                    ImGui::SameLine();
                }
                const AssetDirectoryModel::Entry entry = m_model.entries()[fi];
                ImGui::PushID(fi);
                draw_tile(fi, entry, {cell_w, cell_h});
                ImGui::PopID();
            }
        }
    }
    clipper.End();
    ImGui::PopStyleVar();

    apply_selection(*ImGui::EndMultiSelect());
#endif
}

void AssetBrowserPanel::draw_tile(int32_t fi, const AssetDirectoryModel::Entry& e, ImVec2 size)
{
#ifdef ENGINE_IMGUI
    const bool   renaming = m_rename.is_renaming(e.path);
    const ImVec2 min      = ImGui::GetCursorScreenPos();
    const ImVec2 max      = {min.x + size.x, min.y + size.y};
    ImDrawList*  draw     = ImGui::GetWindowDrawList();
    draw->AddRectFilled(min, max, ImGui::GetColorU32(ImGuiCol_FrameBg), 6.0f);

    ImGui::SetNextItemSelectionUserData(fi);
    ImGui::SetNextItemAllowOverlap();
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 6.0f);
    ImGui::Selectable("##tile", m_selection.contains(e.path), ImGuiSelectableFlags_AllowDoubleClick, size);
    if (e.path == m_scroll_to)
    {
        ImGui::SetScrollHereY();
    }
    ImGui::PopStyleVar();
    if (!renaming)
    {
        handle_entry_item(e);
    }

    const float  pad   = (size.x - k_thumbnail_size) * 0.5f;
    const ImVec2 image = {min.x + pad, min.y + pad};
    const ImVec2 end   = {image.x + k_thumbnail_size, image.y + k_thumbnail_size};
    draw_preview(e, image, end);
    if (!e.is_dir)
    {
        draw->AddRectFilled({image.x, end.y - 3.0f}, end, kind_colour(e.kind));
    }
    if (e.status_missing)
    {
        draw->AddCircleFilled({max.x - 8.0f, min.y + 8.0f}, 4.0f, IM_COL32(220, 70, 70, 230));
    }

    if (renaming)
    {
        ImGui::SetCursorScreenPos({min.x + 2.0f, end.y + 2.0f});
        ImGui::SetNextItemWidth(size.x - 4.0f);
        draw_rename_field();
    }
    else
    {
        // Two lines, broken anywhere: file names have no spaces to break at.
        ImFont*     font  = ImGui::GetFont();
        const float width = size.x - 8.0f;
        const char* text  = e.display_name.c_str();
        const char* last  = text + e.display_name.size();
        float       y     = end.y + 3.0f;
        for (int line = 0; line < 2 && text < last; ++line)
        {
            const char* stop = text;
            font->CalcTextSizeA(ImGui::GetFontSize(), width, 0.0f, text, last, &stop);
            stop                = std::max(stop, text + 1);
            const float  text_w = ImGui::CalcTextSize(text, stop).x;
            const ImVec2 at     = {min.x + (size.x - text_w) * 0.5f, y};
            draw->AddText(at, ImGui::GetColorU32(ImGuiCol_Text), text, stop);
            if (line == 1 && stop < last)
            {
                draw->AddText({at.x + text_w, y}, ImGui::GetColorU32(ImGuiCol_TextDisabled), "~");
            }
            text = stop;
            y += ImGui::GetTextLineHeight();
        }
    }

    ImGui::SetCursorScreenPos(min);
    ImGui::Dummy(size);
#endif
}

void AssetBrowserPanel::draw_preview(const AssetDirectoryModel::Entry& e, ImVec2 min, ImVec2 max) const
{
#ifdef ENGINE_IMGUI
    EditorResourceCache& cache = EditorResourceCache::get();
    ImDrawList*          draw  = ImGui::GetWindowDrawList();
    const bool           thumbnailed =
        (e.kind == AssetKind::Texture || e.kind == AssetKind::Mesh || e.kind == AssetKind::Material) &&
        !e.status_missing;
    if (thumbnailed)
    {
        const auto thumbnail = cache.request_thumbnail(e.path, e.kind);
        if (thumbnail.ready)
        {
            draw->AddImage(reinterpret_cast<ImTextureID>(thumbnail.tex_id), min, max,
                           {thumbnail.uv0[0], thumbnail.uv0[1]}, {thumbnail.uv1[0], thumbnail.uv1[1]});
            return;
        }
    }
    if (GRITexture2D* icon = e.is_dir ? cache.get_folder_icon() : cache.get_type_icon(e.kind))
    {
        draw->AddImage(reinterpret_cast<ImTextureID>(icon->get_native_handle()), min, max);
        return;
    }
    const char*  label = asset_kind_info(e.kind).label;
    const ImVec2 text  = ImGui::CalcTextSize(label);
    draw->AddText({(min.x + max.x - text.x) * 0.5f, (min.y + max.y - text.y) * 0.5f}, kind_colour(e.kind), label);
#endif
}

void AssetBrowserPanel::draw_rename_field()
{
#ifdef ENGINE_IMGUI
    if (m_rename.take_focus())
    {
        ImGui::SetKeyboardFocusHere();
    }
    if (ImGui::InputText("##rename", m_rename.buffer(), AssetRename::k_buffer_size,
                         ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll) ||
        ImGui::IsItemDeactivated())
    {
        apply_rename(m_rename.commit());
    }
#endif
}

void AssetBrowserPanel::handle_entry_item(const AssetDirectoryModel::Entry& e)
{
#ifdef ENGINE_IMGUI
    const bool   hovered = ImGui::IsItemHovered();
    const ImVec2 min     = ImGui::GetItemRectMin();
    const ImVec2 max     = ImGui::GetItemRectMax();

    draw_drag_source(e.path, e.kind, e.display_name);
    if (e.is_dir)
    {
        if (auto target = ImExt::DragDrop::Target<AssetDragPayload>())
        {
            if (target.peek())
            {
                target.draw_operation_feedback(min, max);
                ImGui::SetTooltip("%s into \"%s\"", target.is_copy() ? "Copy" : "Move", e.display_name.c_str());
            }
            if (const auto* p = target.accept())
            {
                drop_into_dir(p, e.path, target.is_copy());
            }
        }
    }
    ImGui::OpenPopupOnItemClick("##entry_ctx", ImGuiPopupFlags_MouseButtonRight);
    if (ImGui::BeginPopup("##entry_ctx"))
    {
        draw_entry_context_menu(e);
        ImGui::EndPopup();
    }
    if (hovered && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
    {
        open_entry(e);
    }
    else if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip))
    {
        draw_hover_tooltip(e);
    }
#endif
}

void AssetBrowserPanel::draw_list_view()
{
#ifdef ENGINE_IMGUI
    const int32_t col_count =
        1 + int32_t(m_col_show_type) + int32_t(m_col_show_size) + int32_t(m_col_show_dirty) + int32_t(m_col_show_tags);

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

    const float header_y0 = ImGui::GetItemRectMin().y;
    const float header_y1 = ImGui::GetItemRectMax().y;
    if (ImGui::IsMouseReleased(ImGuiMouseButton_Right) && ImGui::IsWindowHovered())
    {
        const float my = ImGui::GetMousePos().y;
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

    const int32_t       n = static_cast<int32_t>(m_model.entries().size());
    ImGuiMultiSelectIO* io =
        ImGui::BeginMultiSelect(ImGuiMultiSelectFlags_ClearOnEscape | ImGuiMultiSelectFlags_ClearOnClickVoid |
                                    ImGuiMultiSelectFlags_BoxSelect1d,
                                static_cast<int>(m_selection.paths().size()), n);
    apply_selection(*io);

    ImGuiListClipper clipper;
    clipper.Begin(n);
    if (io->RangeSrcItem != -1)
    {
        clipper.IncludeItemByIndex(static_cast<int>(io->RangeSrcItem));
    }
    if (const auto target = entry_index(m_model.entries(), m_scroll_to))
    {
        clipper.IncludeItemByIndex(*target);
    }
    while (clipper.Step())
    {
        for (int32_t i = clipper.DisplayStart; i < clipper.DisplayEnd; i++)
        {
            if (i >= static_cast<int32_t>(m_model.entries().size()))
            {
                break;
            }
            const AssetDirectoryModel::Entry de = m_model.entries()[i];
            ImGui::PushID(i);
            ImGui::TableNextRow();

            int32_t col = 0;
            ImGui::TableSetColumnIndex(col++);
            draw_row(i, de);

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
                    ImGui::TextColored({0.86f, 0.27f, 0.27f, 1.0f}, "!");
                }
            }
            if (m_col_show_tags)
            {
                ImGui::TableSetColumnIndex(col++);
                ImGui::TextDisabled("%s", tag_line(de.path).c_str());
            }
            ImGui::PopID();
        }
    }
    clipper.End();
    apply_selection(*ImGui::EndMultiSelect());
    ImGui::EndTable();
#endif
}

void AssetBrowserPanel::draw_row(int32_t fi, const AssetDirectoryModel::Entry& e)
{
#ifdef ENGINE_IMGUI
    const bool   renaming = m_rename.is_renaming(e.path);
    const float  icon     = ImGui::GetTextLineHeight();
    const ImVec2 start    = ImGui::GetCursorScreenPos();

    ImGui::SetNextItemSelectionUserData(fi);
    ImGui::SetNextItemAllowOverlap();
    ImGui::Selectable("##row", m_selection.contains(e.path),
                      ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowDoubleClick);
    if (e.path == m_scroll_to)
    {
        ImGui::SetScrollHereY();
    }
    if (!renaming)
    {
        handle_entry_item(e);
    }
    draw_preview(e, start, {start.x + icon, start.y + icon});

    ImGui::SameLine(0.0f, 0.0f);
    ImGui::SetCursorScreenPos({start.x + icon + 6.0f, start.y});
    if (renaming)
    {
        ImGui::SetNextItemWidth(-1.0f);
        draw_rename_field();
    }
    else
    {
        ImGui::TextUnformatted(e.display_name.c_str());
    }
#endif
}

String AssetBrowserPanel::tag_line(const Path& path) const
{
    String     line;
    const auto it = m_state.tags.find(path.string());
    if (it != m_state.tags.end())
    {
        for (const String& tag : it->second)
        {
            line += (line.empty() ? "#" : " #") + tag;
        }
    }
    return line;
}

void AssetBrowserPanel::draw_drag_source(const Path& path, AssetKind kind, const String& name)
{
#ifdef ENGINE_IMGUI
    if (auto src = ImExt::DragDrop::Source<AssetDragPayload>())
    {
        const AssetDragPayload payload = build_drag_payload(
            m_model.assets_root(), m_selection.contains(path) ? m_selection.paths() : Vector<Path>{path});
        src.set_payload(payload);
        if (payload.count <= 1)
        {
            ImGui::Text("%s  [%s]", name.c_str(), asset_kind_info(kind).label);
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

void AssetBrowserPanel::draw_hover_tooltip(const AssetDirectoryModel::Entry& e)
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
        if (m_image_path != e.path)
        {
            m_image_path = e.path;
            int channels = 0;
            if (!stbi_info(e.path.string().c_str(), &m_image_width, &m_image_height, &channels))
            {
                m_image_width = m_image_height = 0;
            }
        }
        if (m_image_width > 0)
        {
            ImGui::TextDisabled("Dimensions:  %d x %d", m_image_width, m_image_height);
        }
    }
    ImGui::TextDisabled("Size:  %.1f KB", (double)e.file_size / 1024.0);

    if (const String tags = tag_line(e.path); !tags.empty())
    {
        ImGui::Separator();
        ImGui::TextDisabled("%s", tags.c_str());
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
