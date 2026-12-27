#pragma once

namespace Ignis
{

struct RenderExtent
{
    uint32_t width  = 0;
    uint32_t height = 0;

    bool operator==(const RenderExtent&) const = default;
};

// ImGui sizes are in points; render targets are in display pixels.
inline RenderExtent to_pixel_extent(float width, float height, float scale_x, float scale_y)
{
    const auto pixels = [](float points, float scale)
    { return points > 0.0f ? static_cast<uint32_t>(points * scale) : 0u; };
    return {pixels(width, scale_x), pixels(height, scale_y)};
}

} // namespace Ignis
