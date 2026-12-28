#pragma once

#include "Ignis/Math/Math.h"

namespace Ignis
{

// The cone responses of a CIE white point near D65, moved along the daylight locus by temperature and off it by tint.
inline Math::Vec3f white_point_cones(float temperature, float tint)
{
    const float x = 0.31271f - temperature * (temperature < 0.0f ? 0.1f : 0.05f);
    const float y = 2.87f * x - 3.0f * x * x - 0.27509507f + tint * 0.05f;
    const float X = x / y;
    const float Z = (1.0f - x - y) / y;
    return {0.7328f * X + 0.4296f - 0.1624f * Z, -0.7036f * X + 1.6975f + 0.0061f * Z,
            0.0030f * X + 0.0136f + 0.9834f * Z};
}

// What Grading.hlsl scales the cone responses by; both run from -1 to 1, and positive temperature warms.
inline Math::Vec3f white_balance_scale(float temperature, float tint)
{
    if (temperature == 0.0f && tint == 0.0f)
    {
        return Math::Vec3f::one();
    }
    const Math::Vec3f neutral = white_point_cones(0.0f, 0.0f);
    const Math::Vec3f moved   = white_point_cones(temperature, tint);
    return {neutral.x / moved.x, neutral.y / moved.y, neutral.z / moved.z};
}

} // namespace Ignis
