#include "edpch.h"
#include "GpuTimingsPanel.h"
#include "UI/ImExt/Widgets.h"

#include <Ignis/Rendering/Core/RenderSystem.h>
#include <imgui.h>

namespace Ignis
{

namespace
{

void graph(const char* label, const TimingHistory& history)
{
    char overlay[64];
    std::snprintf(overlay, sizeof(overlay), "%s %.2f ms, peak %.2f", label, history.average(), history.peak());
    ImGui::PushID(label);
    ImGui::PlotLines("##graph", history.values().data(), static_cast<int>(history.values().size()), 0, overlay, 0.0f,
                     history.peak() * 1.4f + 0.1f, {-FLT_MIN, ImGui::GetFontSize() * 3.0f});
    ImGui::PopID();
}

} // namespace

void GpuTimingsPanel::update(float ts)
{
    if (m_frozen)
    {
        return;
    }
    const Vector<GRIPassTiming>& timings = RenderSystem::get_gri()->get_pass_timings();
    float                        total   = 0.0f;
    for (const GRIPassTiming& timing : timings)
    {
        total += timing.milliseconds;
    }
    m_gpu.push(ts, total);
    m_frame.push(ts, ts * 1000.0f);

    m_since_refresh += ts;
    if (m_since_refresh >= 0.25f)
    {
        m_timings       = timings;
        m_since_refresh = 0.0f;
    }
}

void GpuTimingsPanel::draw()
{
    if (ImExt::Pill(m_frozen ? "Frozen" : "Freeze", m_frozen))
    {
        m_frozen = !m_frozen;
    }
    graph("Frame", m_frame);
    graph("GPU passes", m_gpu);
    if (m_timings.empty())
    {
        ImGui::TextDisabled("No timings yet.");
        return;
    }

    float longest = 0.001f;
    for (const GRIPassTiming& timing : m_timings)
    {
        longest = std::max(longest, timing.milliseconds);
    }
    for (uint32_t index = 0; index < static_cast<uint32_t>(TimingGroup::Count); ++index)
    {
        const TimingGroup group = static_cast<TimingGroup>(index);
        float             sum   = 0.0f;
        uint32_t          count = 0;
        for (const GRIPassTiming& timing : m_timings)
        {
            if (timing_group_of(timing.name) == group)
            {
                sum += timing.milliseconds;
                ++count;
            }
        }
        if (count == 0)
        {
            continue;
        }
        char heading[96];
        std::snprintf(heading, sizeof(heading), "%s   %.2f ms###%u", timing_group_name(group), sum, index);
        if (!ImGui::CollapsingHeader(heading, ImGuiTreeNodeFlags_DefaultOpen) ||
            !ImGui::BeginTable(timing_group_name(group), 2, ImGuiTableFlags_SizingStretchProp))
        {
            continue;
        }
        ImGui::TableSetupColumn("pass", ImGuiTableColumnFlags_WidthStretch, 0.5f);
        ImGui::TableSetupColumn("time", ImGuiTableColumnFlags_WidthStretch, 0.5f);
        for (const GRIPassTiming& timing : m_timings)
        {
            if (timing_group_of(timing.name) != group)
            {
                continue;
            }
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(timing.name.c_str());
            ImGui::TableNextColumn();
            char value[32];
            std::snprintf(value, sizeof(value), "%.2f", timing.milliseconds);
            ImGui::ProgressBar(timing.milliseconds / longest, {-FLT_MIN, 0.0f}, value);
        }
        ImGui::EndTable();
    }
    ImGui::Spacing();
    ImGui::TextDisabled("Passes overlap on Apple GPUs, so their times do not add up to a frame.");
}

} // namespace Ignis
