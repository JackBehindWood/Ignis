#pragma once

#include <Ignis/Math/Math.h>

namespace Ignis::ColourWheel
{

// A colour control as a grade reads it: a level all channels share, and a tint that adds up to nothing.
struct Value
{
    float       level;
    Math::Vec2f puck; // within the unit disc: red to the right, green up and left, blue down and left
};

// `reach` is how far a channel moves from the level with the puck at the rim.
inline Value split(const Math::Vec3f& rgb, float reach)
{
    const float level = (rgb.x + rgb.y + rgb.z) / 3.0f;
    return {level, {(rgb.x - level) / reach, (rgb.y - rgb.z) / (std::sqrt(3.0f) * reach)}};
}

inline Math::Vec3f join(const Value& value, float reach)
{
    const float x = value.puck.x * reach;
    const float y = value.puck.y * reach * std::sqrt(3.0f) * 0.5f;
    return {value.level + x, value.level - x * 0.5f + y, value.level - x * 0.5f - y};
}

} // namespace Ignis::ColourWheel
