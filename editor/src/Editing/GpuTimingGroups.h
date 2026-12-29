#pragma once

#include <Ignis/Foundation/Foundation.h>

namespace Ignis
{

// The stage of the frame a pass belongs to, in the order they are listed.
enum class TimingGroup : uint8_t
{
    Geometry,
    Lighting,
    AntiAliasing,
    Post,
    Editor,
    Other,
    Count
};

const char* timing_group_name(TimingGroup group);
TimingGroup timing_group_of(StringView pass);

// The values of the last couple of seconds, oldest first, for a graph.
class TimingHistory
{
public:
    static constexpr float k_seconds = 2.0f;

    void push(float elapsed, float milliseconds);

    const Vector<float>& values() const
    {
        return m_values;
    }
    float average() const;
    float peak() const;

private:
    Vector<float> m_values;
    Vector<float> m_elapsed; // the frame time each value covers
    float         m_covered = 0.0f;
};

} // namespace Ignis
