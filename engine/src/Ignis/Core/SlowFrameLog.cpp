#include "igpch.h"
#include "SlowFrameLog.h"

namespace Ignis
{

SlowFrameLog& SlowFrameLog::get()
{
    static SlowFrameLog s_log;
    return s_log;
}

void SlowFrameLog::begin()
{
    m_parts.clear();
    m_start = std::chrono::steady_clock::now();
    m_last  = m_start;
}

void SlowFrameLog::mark(const char* part)
{
    const auto now = std::chrono::steady_clock::now();
    m_parts.push_back({part, std::chrono::duration<float, std::milli>(now - m_last).count()});
    m_last = now;
}

String SlowFrameLog::finish(float limit_ms)
{
    const float total = std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - m_start).count();
    if (total <= limit_ms)
    {
        return {};
    }
    std::sort(m_parts.begin(), m_parts.end(),
              [](const Part& a, const Part& b) { return a.milliseconds > b.milliseconds; });
    String text = std::format("{:.0f} ms", total);
    for (const Part& part : m_parts)
    {
        // The rest are too small to be the reason.
        if (part.milliseconds < 1.0f)
        {
            break;
        }
        text += std::format(", {} {:.0f}", part.name, part.milliseconds);
    }
    return text;
}

} // namespace Ignis
