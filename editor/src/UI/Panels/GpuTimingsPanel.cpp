#include "edpch.h"
#include "GpuTimingsPanel.h"

#include <Ignis/Rendering/RenderSystem.h>
#include <imgui.h>

namespace Ignis
{

PanelId GpuTimingsPanel::get_id() const
{
    return 9;
}

void GpuTimingsPanel::update(float ts, IWorkspaceData* /*ctx*/)
{
    m_since_refresh += ts;
    if (m_since_refresh >= 0.25f)
    {
        m_timings       = RenderSystem::get_gri()->get_pass_timings();
        m_since_refresh = 0.0f;
    }
}

void GpuTimingsPanel::draw(IWorkspaceData* /*ctx*/)
{
    if (m_timings.empty())
    {
        ImGui::TextUnformatted("No timings yet.");
        return;
    }

    if (ImGui::BeginTable("passes", 2, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV))
    {
        ImGui::TableSetupColumn("Pass", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("ms", ImGuiTableColumnFlags_WidthFixed, 70.0f);
        ImGui::TableHeadersRow();

        float total = 0.0f;
        for (const GRIPassTiming& timing : m_timings)
        {
            total += timing.milliseconds;
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(timing.name.c_str());
            ImGui::TableNextColumn();
            ImGui::Text("%6.2f", timing.milliseconds);
        }
        ImGui::TableNextColumn();
        ImGui::TextUnformatted("Total of passes");
        ImGui::TableNextColumn();
        ImGui::Text("%6.2f", total);
        ImGui::EndTable();
    }
}

} // namespace Ignis
