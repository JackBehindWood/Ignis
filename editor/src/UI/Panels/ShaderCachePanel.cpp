#include "edpch.h"
#include "ShaderCachePanel.h"

#include <Ignis/Core/Shell.h>
#include <Ignis/Rendering/Renderer.h>

namespace Ignis
{
namespace
{

constexpr float k_refresh_seconds = 2.0f;

const char* stage_name(GRIShaderStage stage)
{
    switch (stage)
    {
        case GRIShaderStage::Vertex:
            return "Vertex";
        case GRIShaderStage::Pixel:
            return "Pixel";
        case GRIShaderStage::Compute:
            return "Compute";
        default:
            return "?";
    }
}

const char* origin_name(ShaderOrigin origin)
{
    switch (origin)
    {
        case ShaderOrigin::Compiled:
            return "compiled";
        case ShaderOrigin::ProjectCache:
            return "project cache";
        case ShaderOrigin::EngineCache:
            return "engine cache";
    }
    return "?";
}

// Ordered by how much attention a row needs, so a parent can show the worst of its children.
int severity(ShaderState state)
{
    switch (state)
    {
        case ShaderState::Ready:
            return 0;
        case ShaderState::Stale:
            return 1;
        case ShaderState::Compiling:
            return 2;
        case ShaderState::Failed:
            return 3;
    }
    return 0;
}

void draw_state(ShaderState state)
{
    switch (state)
    {
        case ShaderState::Ready:
            ImGui::TextDisabled("ready");
            break;
        case ShaderState::Stale:
            ImGui::TextColored(ImVec4(0.95f, 0.75f, 0.25f, 1.0f), "stale");
            break;
        case ShaderState::Compiling:
            ImGui::TextColored(ImVec4(0.4f, 0.8f, 0.95f, 1.0f), "compiling");
            break;
        case ShaderState::Failed:
            ImGui::TextColored(ImVec4(0.95f, 0.35f, 0.35f, 1.0f), "failed");
            break;
    }
}

String defines_text(const Vector<Pair<String, String>>& defines)
{
    String out;
    for (const auto& [name, value] : defines)
    {
        out += (out.empty() ? "" : " ") + name + (value.empty() ? "" : "=" + value);
    }
    return out;
}

String row_key(const ShaderRecord& record)
{
    return record.source_path.string() + "|" + stage_name(record.stage) + "|" + defines_text(record.defines);
}

void draw_size(uint64_t bytes)
{
    ImGui::Text("%.1f KB", static_cast<double>(bytes) / 1024.0);
}

} // namespace

PanelId ShaderCachePanel::get_id() const
{
    return 7;
}

void ShaderCachePanel::update(float ts, IWorkspaceData* ctx)
{
    bool changed = false;
    if (!m_queued.empty())
    {
        size_t failed = 0;
        for (const Path& source : m_queued)
        {
            failed += Renderer::recompile_shader(source) ? 0 : 1;
        }
        m_status = "Recompiled " + std::to_string(m_queued.size() - failed) + " of " + std::to_string(m_queued.size());
        m_queued.clear();
        changed = true;
    }
    if (m_clear_queued)
    {
        m_status       = "Deleted " + std::to_string(ShaderCache::get().clear_disk_cache()) + " blob(s)";
        m_clear_queued = false;
        changed        = true;
    }

    m_since_refresh += ts;
    if (changed || m_since_refresh >= k_refresh_seconds || m_generation != ShaderCache::get().generation())
    {
        refresh();
    }
}

void ShaderCachePanel::refresh()
{
    m_generation    = ShaderCache::get().generation();
    m_since_refresh = 0.0f;
    m_records       = ShaderCache::get().records();
    std::sort(m_records.begin(), m_records.end(),
              [](const ShaderRecord& a, const ShaderRecord& b) { return row_key(a) < row_key(b); });
}

void ShaderCachePanel::draw(IWorkspaceData* ctx)
{
    draw_toolbar();
    ImGui::Separator();
    draw_tree();
    draw_details();
}

void ShaderCachePanel::draw_toolbar()
{
    const auto queue = [&](bool stale_only)
    {
        for (const ShaderRecord& record : m_records)
        {
            const bool wanted = record.loaded && (!stale_only || record.state != ShaderState::Ready);
            if (wanted && std::find(m_queued.begin(), m_queued.end(), record.source_path) == m_queued.end())
            {
                m_queued.push_back(record.source_path);
            }
        }
    };

    if (ImGui::Button("Recompile All"))
    {
        queue(false);
    }
    ImGui::SameLine();
    if (ImGui::Button("Recompile Stale"))
    {
        queue(true);
    }
    ImGui::SameLine();
    ImGui::BeginDisabled(!ShaderCache::get().can_clear_disk_cache());
    if (ImGui::Button("Clear Disk Cache"))
    {
        ImGui::OpenPopup("##clear_shader_cache");
    }
    ImGui::EndDisabled();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled) && !ShaderCache::get().can_clear_disk_cache())
    {
        ImGui::SetTooltip("Open a project: the engine cache is never cleared from here");
    }
    if (ImGui::BeginPopup("##clear_shader_cache"))
    {
        ImGui::Text("Delete the compiled shaders of this project?");
        if (ImGui::Button("Delete"))
        {
            m_clear_queued = true;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }

    ImGui::SetNextItemWidth(200.0f);
    ImGui::InputTextWithHint("##shader_filter", "Filter", m_filter, sizeof(m_filter));
    ImGui::SameLine();
    ImGui::Checkbox("Errors only", &m_errors_only);
    if (!m_status.empty())
    {
        ImGui::SameLine();
        ImGui::TextDisabled("%s", m_status.c_str());
    }
}

bool ShaderCachePanel::is_visible(const ShaderRecord& record) const
{
    if (m_errors_only && record.state != ShaderState::Failed)
    {
        return false;
    }
    return m_filter[0] == '\0' || record.source_path.string().find(m_filter) != String::npos;
}

void ShaderCachePanel::draw_tree()
{
    constexpr ImGuiTableFlags k_flags =
        ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY | ImGuiTableFlags_Resizable;
    if (!ImGui::BeginTable("##shaders", 6, k_flags, ImVec2(0.0f, ImGui::GetContentRegionAvail().y * 0.65f)))
    {
        return;
    }
    ImGui::TableSetupScrollFreeze(0, 1);
    ImGui::TableSetupColumn("Shader", ImGuiTableColumnFlags_WidthStretch);
    ImGui::TableSetupColumn("Origin", ImGuiTableColumnFlags_WidthFixed, 100.0f);
    ImGui::TableSetupColumn("State", ImGuiTableColumnFlags_WidthFixed, 70.0f);
    ImGui::TableSetupColumn("Bytecode Hash", ImGuiTableColumnFlags_WidthFixed, 130.0f);
    ImGui::TableSetupColumn("Size", ImGuiTableColumnFlags_WidthFixed, 70.0f);
    ImGui::TableSetupColumn("Actions", ImGuiTableColumnFlags_WidthFixed, 130.0f);
    ImGui::TableHeadersRow();

    for (size_t first = 0; first < m_records.size();)
    {
        size_t last = first + 1;
        while (last < m_records.size() && m_records[last].source_path == m_records[first].source_path)
        {
            ++last;
        }
        draw_source(first, last);
        first = last;
    }
    ImGui::EndTable();
}

void ShaderCachePanel::draw_source(size_t first, size_t last)
{
    ShaderState worst   = ShaderState::Ready;
    uint64_t    size    = 0;
    bool        loaded  = false;
    bool        visible = false;
    for (size_t i = first; i < last; ++i)
    {
        const ShaderRecord& record = m_records[i];
        worst                      = severity(record.state) > severity(worst) ? record.state : worst;
        size += record.disk_size;
        loaded |= record.loaded;
        visible |= is_visible(record);
    }
    if (!visible)
    {
        return;
    }

    const ShaderRecord& head = m_records[first];
    ImGui::PushID(head.source_path.string().c_str());
    ImGui::TableNextRow();
    ImGui::TableSetColumnIndex(0);
    const String name = head.is_inline ? head.source_path.string() + " (inline)" : head.source_path.filename().string();
    const bool   open = ImGui::TreeNodeEx("##source", ImGuiTreeNodeFlags_DefaultOpen, "%s", name.c_str());
    ImGui::TableSetColumnIndex(2);
    draw_state(worst);
    ImGui::TableSetColumnIndex(4);
    draw_size(size);
    ImGui::TableSetColumnIndex(5);
    ImGui::BeginDisabled(!loaded);
    if (ImGui::SmallButton("Recompile"))
    {
        m_queued.push_back(head.source_path);
    }
    ImGui::EndDisabled();
    if (!head.is_inline)
    {
        ImGui::SameLine();
        if (ImGui::SmallButton("Open"))
        {
            Shell::open_in_text_editor(head.source_path);
        }
    }

    if (open)
    {
        for (size_t i = first; i < last; ++i)
        {
            const ShaderRecord& record = m_records[i];
            if (!is_visible(record))
            {
                continue;
            }
            const String key     = row_key(record);
            const String defines = defines_text(record.defines);
            const String label   = String(stage_name(record.stage)) + (defines.empty() ? "" : "  " + defines);

            ImGui::PushID(key.c_str());
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            if (ImGui::Selectable(label.c_str(), m_selected == key, ImGuiSelectableFlags_SpanAllColumns))
            {
                m_selected = key;
            }
            ImGui::TableSetColumnIndex(1);
            ImGui::TextUnformatted(origin_name(record.origin));
            ImGui::TableSetColumnIndex(2);
            draw_state(record.state);
            ImGui::TableSetColumnIndex(3);
            ImGui::Text("%016llx", static_cast<unsigned long long>(record.bytecode_hash));
            ImGui::TableSetColumnIndex(4);
            draw_size(record.disk_size);
            ImGui::PopID();
        }
        ImGui::TreePop();
    }
    ImGui::PopID();
}

void ShaderCachePanel::draw_details()
{
    const auto it = std::find_if(m_records.begin(), m_records.end(),
                                 [&](const ShaderRecord& record) { return row_key(record) == m_selected; });
    ImGui::BeginChild("##shader_details");
    if (it == m_records.end())
    {
        ImGui::TextDisabled("Select a stage to see its includes and errors.");
    }
    else
    {
        ImGui::TextWrapped("%s", it->source_path.string().c_str());
        ImGui::SeparatorText("Includes");
        if (it->dependencies.empty())
        {
            ImGui::TextDisabled("none");
        }
        for (const ShaderDependency& dependency : it->dependencies)
        {
            const bool changed = std::find(it->changed_dependencies.begin(), it->changed_dependencies.end(),
                                           dependency.path) != it->changed_dependencies.end();
            ImGui::BulletText("%s%s", dependency.path.string().c_str(), changed ? "  (changed)" : "");
        }
        if (!it->last_error.empty())
        {
            ImGui::SeparatorText("Last error");
            ImGui::TextWrapped("%s", it->last_error.c_str());
        }
    }
    ImGui::EndChild();
}

} // namespace Ignis
