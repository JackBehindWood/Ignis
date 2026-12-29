#include <Ignis.h>
#include "Editing/GpuTimingGroups.h"

namespace Ignis
{

const char* timing_group_name(TimingGroup group)
{
    constexpr const char* k_names[] = {"Geometry", "Lighting", "Anti-aliasing", "Post", "Editor", "Other"};
    return k_names[static_cast<size_t>(group)];
}

TimingGroup timing_group_of(StringView pass)
{
    struct Rule
    {
        StringView  prefix;
        TimingGroup group;
    };
    static constexpr Rule k_rules[] = {
        {"GPUCull", TimingGroup::Geometry},
        {"DepthPrePass", TimingGroup::Geometry},
        {"GBuffer", TimingGroup::Geometry},
        {"ForwardScene", TimingGroup::Geometry},
        {"Transparent", TimingGroup::Geometry},
        {"Shadow", TimingGroup::Lighting},
        {"LightClusters", TimingGroup::Lighting},
        {"DeferredLighting", TimingGroup::Lighting},
        {"Atmosphere", TimingGroup::Lighting},
        {"SkyLight", TimingGroup::Lighting},
        {"SurfacePrePass", TimingGroup::Geometry},
        {"DepthFill", TimingGroup::Geometry},
        {"ScreenInputs", TimingGroup::Lighting},
        {"DepthPyramid", TimingGroup::Lighting},
        {"ColourPyramid", TimingGroup::Lighting},
        {"ColourHistory", TimingGroup::Lighting},
        {"Ambient", TimingGroup::Lighting},
        {"Denoise", TimingGroup::Lighting},
        {"Reflect", TimingGroup::Lighting},
        {"Sky", TimingGroup::Lighting},
        {"Motion", TimingGroup::AntiAliasing},
        {"Temporal", TimingGroup::AntiAliasing},
        {"ColourResolve", TimingGroup::AntiAliasing},
        {"DepthResolve", TimingGroup::AntiAliasing},
        {"FarthestDepth", TimingGroup::AntiAliasing},
        {"Histogram", TimingGroup::Post},
        {"Adapt", TimingGroup::Post},
        {"Bloom", TimingGroup::Post},
        {"Develop", TimingGroup::Post},
        {"Output", TimingGroup::Post},
        {"Editor", TimingGroup::Editor},
        {"Selection", TimingGroup::Editor},
        {"Outline", TimingGroup::Editor},
        {"ForwardOverlay", TimingGroup::Editor},
    };
    for (const Rule& rule : k_rules)
    {
        if (pass.starts_with(rule.prefix))
        {
            return rule.group;
        }
    }
    return TimingGroup::Other;
}

void TimingHistory::push(float elapsed, float milliseconds)
{
    m_values.push_back(milliseconds);
    m_elapsed.push_back(elapsed);
    m_covered += elapsed;
    size_t old = 0;
    while (old + 1 < m_values.size() && m_covered - m_elapsed[old] >= k_seconds)
    {
        m_covered -= m_elapsed[old];
        ++old;
    }
    m_values.erase(m_values.begin(), m_values.begin() + static_cast<std::ptrdiff_t>(old));
    m_elapsed.erase(m_elapsed.begin(), m_elapsed.begin() + static_cast<std::ptrdiff_t>(old));
}

float TimingHistory::average() const
{
    float sum = 0.0f;
    for (const float value : m_values)
    {
        sum += value;
    }
    return m_values.empty() ? 0.0f : sum / static_cast<float>(m_values.size());
}

float TimingHistory::peak() const
{
    return m_values.empty() ? 0.0f : *std::max_element(m_values.begin(), m_values.end());
}

} // namespace Ignis
