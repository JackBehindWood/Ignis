#pragma once

#include <chrono>

namespace Ignis
{

inline constexpr float k_slow_frame_ms = 50.0f;

// Where a frame's time went, said only for a slow one. Main thread only.
class SlowFrameLog
{
public:
    static SlowFrameLog& get();

    void begin();
    // The time since the last mark, or since begin, belongs to `part`, which has to outlive the frame.
    void mark(const char* part);
    // The parts of the frame, longest first, if it took over `limit_ms`; empty otherwise.
    String finish(float limit_ms = k_slow_frame_ms);

private:
    struct Part
    {
        const char* name;
        float       milliseconds;
    };

    std::chrono::steady_clock::time_point m_start, m_last;
    Vector<Part>                          m_parts;
};

} // namespace Ignis
