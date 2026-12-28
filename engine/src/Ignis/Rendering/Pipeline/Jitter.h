#pragma once

#include "Ignis/Math/Math.h"

#include <cstdint>

namespace Ignis
{

inline constexpr uint32_t k_jitter_samples = 16;

// The index-th number (from 1) of the Halton sequence, in [0, 1).
inline float halton(uint32_t index, uint32_t base)
{
    float result   = 0.0f;
    float fraction = 1.0f;
    while (index > 0)
    {
        fraction /= static_cast<float>(base);
        result += fraction * static_cast<float>(index % base);
        index /= base;
    }
    return result;
}

// Where a frame samples its pixels, in pixels from their centres.
inline Math::Vec2f jitter_pixels(uint32_t frame)
{
    const uint32_t index = frame % k_jitter_samples + 1;
    return {halton(index, 2) - 0.5f, halton(index, 3) - 0.5f};
}

// The same as a clip space offset. Pixels run down, clip space up.
inline Math::Vec2f jitter_ndc(uint32_t frame, uint32_t width, uint32_t height)
{
    const Math::Vec2f pixels = jitter_pixels(frame);
    return {2.0f * pixels.x / static_cast<float>(width), -2.0f * pixels.y / static_cast<float>(height)};
}

// Moves what a column major projection draws by offset in normalised device coordinates.
inline Math::Mat4f offset_clip(const Math::Mat4f& matrix, const Math::Vec2f& offset)
{
    Math::Mat4f out = matrix;
    for (uint32_t column = 0; column < 4; ++column)
    {
        out.m[column * 4 + 0] += offset.x * matrix.m[column * 4 + 3];
        out.m[column * 4 + 1] += offset.y * matrix.m[column * 4 + 3];
    }
    return out;
}

} // namespace Ignis
