#include "edpch.h"
#include "UI/Panels/Tools/ConsolePanel.h"
#include "UI/ImExt/Widgets.h"

#include <Ignis/Core/Shell.h>
#include <Ignis/UI/ImGuiLayer.h>

namespace Ignis
{

namespace
{

ImU32 level_colour(spdlog::level::level_enum level)
{
    switch (level)
    {
        case k_user_level:
            return IM_COL32(60, 215, 130, 255);
        case spdlog::level::trace:
            return IM_COL32(120, 120, 130, 255);
        case spdlog::level::debug:
            return IM_COL32(150, 125, 200, 255);
        case spdlog::level::warn:
            return IM_COL32(242, 194, 50, 255);
        case spdlog::level::err:
            return IM_COL32(230, 90, 76, 255);
        case spdlog::level::critical:
            return IM_COL32(245, 50, 35, 255);
        default:
            return IM_COL32(205, 205, 205, 255);
    }
}

} // namespace

void ConsolePanel::draw()
{
    refresh();
    draw_toolbar();

    const ImGuiStyle& style    = ImGui::GetStyle();
    const bool        detail   = m_selection.Size == 1;
    const float       detail_h = detail ? ImGui::GetTextLineHeightWithSpacing() * 5.0f : 0.0f;
    const float       input_h  = ImGui::GetFrameHeight() + style.ItemSpacing.y;
    const float rows_h = ImGui::GetContentRegionAvail().y - input_h - (detail ? detail_h + style.ItemSpacing.y : 0.0f);

    draw_rows(std::max(rows_h, ImGui::GetTextLineHeightWithSpacing()));
    if (detail)
    {
        draw_detail(detail_h);
    }
    draw_input();
}

void ConsolePanel::refresh()
{
    ConsoleSink&   sink     = ConsoleSink::get();
    const uint64_t revision = sink.revision();
    if (revision != m_revision)
    {
        m_revision       = revision;
        m_entries        = sink.snapshot();
        m_filter_changed = true;
    }
    if (m_filter_changed)
    {
        m_rows           = build_rows(m_entries, m_filter);
        m_filter_changed = false;
    }
}

void ConsolePanel::draw_toolbar()
{
    if (ImExt::Pill("Clear", false))
    {
        ConsoleSink::get().clear();
        m_selection.Clear();
    }

    const LevelCounts counts = count_levels(m_entries);
    for (size_t i = 0; i < k_level_count; ++i)
    {
        const auto   level = static_cast<spdlog::level::level_enum>(i);
        const String label =
            String(level_name(level)) + " " + std::to_string(counts[i]) + "###level" + std::to_string(i);
        ImGui::SameLine();
        if (ImExt::Pill(label.c_str(), m_filter.levels[i], level_colour(level)))
        {
            m_filter.levels[i] = !m_filter.levels[i];
            m_filter_changed   = true;
        }
    }

    ImGui::SameLine();
    if (ImExt::Pill("Collapse", m_filter.collapse))
    {
        m_filter.collapse = !m_filter.collapse;
        m_filter_changed  = true;
    }
    ImGui::SameLine();
    if (ImExt::Pill("Follow", m_auto_scroll))
    {
        m_auto_scroll = !m_auto_scroll;
    }

    ImGui::SameLine();
    ImGui::SetNextItemWidth(std::max(ImGui::GetContentRegionAvail().x, 80.0f));
    if (ImGui::InputTextWithHint("##search", "Search", m_search_buf, sizeof(m_search_buf)))
    {
        m_filter.search  = m_search_buf;
        m_filter_changed = true;
    }
}

void ConsolePanel::draw_rows(float height)
{
    ImFont* mono = ImGuiLayer::mono_font();
    if (mono)
    {
        ImGui::PushFont(mono);
    }
    ImGui::BeginChild("##console_rows", {0.0f, height}, ImGuiChildFlags_Borders);
    if (m_rows.empty())
    {
        ImExt::EmptyState(m_entries.empty() ? "Nothing logged yet" : "No entry matches the filter");
    }

    // Rows are selected by entry id, which stays when older entries drop out.
    m_selection.UserData                = this;
    m_selection.AdapterIndexToStorageId = [](ImGuiSelectionBasicStorage* storage, int index)
    {
        const auto* panel = static_cast<const ConsolePanel*>(storage->UserData);
        return static_cast<ImGuiID>(panel->m_entries[panel->m_rows[index].index].id);
    };
    const int count = static_cast<int>(m_rows.size());
    auto*     io    = ImGui::BeginMultiSelect(ImGuiMultiSelectFlags_ClearOnEscape | ImGuiMultiSelectFlags_BoxSelect1d,
                                              m_selection.Size, count);
    m_selection.ApplyRequests(io);

    const float      row_h = ImGui::GetTextLineHeightWithSpacing();
    ImGuiListClipper clipper;
    clipper.Begin(count, row_h);
    if (io->RangeSrcItem != -1)
    {
        clipper.IncludeItemByIndex(static_cast<int>(io->RangeSrcItem));
    }
    while (clipper.Step())
    {
        for (int i = clipper.DisplayStart; i < clipper.DisplayEnd; ++i)
        {
            const ConsoleRow& row   = m_rows[i];
            const LogEntry&   entry = m_entries[row.index];
            const ImGuiID     id    = static_cast<ImGuiID>(entry.id);
            ImGui::PushID(static_cast<int>(id));
            ImExt::RowStripe(i, row_h);

            const ImVec2 start = ImGui::GetCursorScreenPos();
            ImGui::SetNextItemSelectionUserData(i);
            ImGui::Selectable("##row", m_selection.Contains(id), ImGuiSelectableFlags_AllowDoubleClick);
            if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
            {
                open_source(entry);
            }
            if (ImGui::BeginPopupContextItem("##row_menu"))
            {
                if (ImGui::MenuItem("Copy"))
                {
                    copy_rows(true);
                }
                if (ImGui::MenuItem("Copy All"))
                {
                    copy_rows(false);
                }
                if (ImGui::MenuItem("Open Source", nullptr, false, !entry.file.empty()))
                {
                    open_source(entry);
                }
                ImGui::EndPopup();
            }

            ImDrawList* draw = ImGui::GetWindowDrawList();
            draw->AddRectFilled(start, {start.x + 3.0f, start.y + ImGui::GetTextLineHeight()},
                                level_colour(entry.level));
            const float time_w = ImGui::CalcTextSize(entry.timestamp.c_str()).x;
            draw->AddText({start.x + 9.0f, start.y}, ImGui::GetColorU32(ImGuiCol_TextDisabled),
                          entry.timestamp.c_str());
            const float  text_x = start.x + 9.0f + time_w + 10.0f;
            const size_t eol    = entry.message.find('\n');
            draw->AddText({text_x, start.y}, level_colour(entry.level), entry.message.c_str(),
                          entry.message.c_str() + std::min(eol, entry.message.size()));
            if (row.count > 1)
            {
                const String badge = std::to_string(row.count);
                const float  w     = ImGui::CalcTextSize(badge.c_str()).x;
                const float  right = ImGui::GetItemRectMax().x - 6.0f;
                draw->AddRectFilled({right - w - 10.0f, start.y}, {right, start.y + ImGui::GetTextLineHeight()},
                                    ImGui::GetColorU32(ImGuiCol_Header), 8.0f);
                draw->AddText({right - w - 5.0f, start.y}, ImGui::GetColorU32(ImGuiCol_Text), badge.c_str());
            }
            ImGui::PopID();
        }
    }
    io = ImGui::EndMultiSelect();
    m_selection.ApplyRequests(io);

    if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_C))
    {
        copy_rows(true);
    }
    if (m_auto_scroll && ImGui::GetScrollY() >= ImGui::GetScrollMaxY())
    {
        ImGui::SetScrollHereY(1.0f);
    }
    ImGui::EndChild();
    if (mono)
    {
        ImGui::PopFont();
    }
}

void ConsolePanel::draw_detail(float height)
{
    ImGui::BeginChild("##console_detail", {0.0f, height}, ImGuiChildFlags_Borders);
    for (const ConsoleRow& row : m_rows)
    {
        const LogEntry& entry = m_entries[row.index];
        if (!m_selection.Contains(static_cast<ImGuiID>(entry.id)))
        {
            continue;
        }
        if (!entry.file.empty())
        {
            const String where = Path(entry.file).filename().string() + ":" + std::to_string(entry.line);
            if (ImGui::TextLink(where.c_str()))
            {
                open_source(entry);
            }
        }
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextUnformatted(entry.message.c_str());
        ImGui::PopTextWrapPos();
        break;
    }
    ImGui::EndChild();
}

void ConsolePanel::draw_input()
{
    ImGui::SetNextItemWidth(-FLT_MIN);
    if (!ImGui::InputTextWithHint("##cmd", "Run command...", m_input_buf, sizeof(m_input_buf),
                                  ImGuiInputTextFlags_EnterReturnsTrue) ||
        m_input_buf[0] == '\0')
    {
        return;
    }
    if (m_input_buf[0] == '/')
    {
        IG_ERROR("Command system not in place yet!");
    }
    else
    {
        ConsoleSink::get().push_user_input(m_input_buf);
    }
    m_input_buf[0] = '\0';
    ImGui::SetKeyboardFocusHere(-1);
}

void ConsolePanel::copy_rows(bool selected_only) const
{
    Vector<size_t> indices;
    for (const ConsoleRow& row : m_rows)
    {
        if (!selected_only || m_selection.Contains(static_cast<ImGuiID>(m_entries[row.index].id)))
        {
            indices.push_back(row.index);
        }
    }
    ImGui::SetClipboardText(copy_text(m_entries, indices).c_str());
}

void ConsolePanel::open_source(const LogEntry& entry) const
{
    const Path file = source_path(entry.file, Path(IG_REPO_DIR) / "build");
    if (file.empty())
    {
        return;
    }
    if (!Filesystem::exists(file))
    {
        IG_WARN("Source file '{}' was not found", file.string());
        return;
    }
    Shell::open_in_text_editor(file, entry.line);
}

} // namespace Ignis
