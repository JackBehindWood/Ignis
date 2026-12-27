#pragma once

#include <cmath>

namespace Ignis::Math
{

struct LinearColour
{
    union
    {
        struct
        {
            float r, g, b, a;
        };
        float data[4];
    };

    constexpr LinearColour()
        : r(1.0f),
          g(1.0f),
          b(1.0f),
          a(1.0f)
    {
    }
    constexpr LinearColour(float r, float g, float b, float a = 1.0f)
        : r(r),
          g(g),
          b(b),
          a(a)
    {
    }

    constexpr bool operator==(const LinearColour& o) const
    {
        return r == o.r && g == o.g && b == o.b && a == o.a;
    }
    constexpr bool operator!=(const LinearColour& o) const
    {
        return !(*this == o);
    }
};

static_assert(sizeof(LinearColour) == 16);

// Alpha is coverage, not colour, and stays as it is.
inline LinearColour srgb_to_linear(const LinearColour& c)
{
    auto decode = [](float v) { return v <= 0.04045f ? v / 12.92f : std::pow((v + 0.055f) / 1.055f, 2.4f); };
    return {decode(c.r), decode(c.g), decode(c.b), c.a};
}

inline LinearColour linear_to_srgb(const LinearColour& c)
{
    auto encode = [](float v) { return v <= 0.0031308f ? v * 12.92f : 1.055f * std::pow(v, 1.0f / 2.4f) - 0.055f; };
    return {encode(c.r), encode(c.g), encode(c.b), c.a};
}

} // namespace Ignis::Math
