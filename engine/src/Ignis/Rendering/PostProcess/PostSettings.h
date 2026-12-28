#pragma once

namespace Ignis
{

// How a scene's image is developed. Plain values, so settings from several sources can be blended.
struct PostSettings
{
    float    exposure   = 0.0f; // log2 of what scene radiance is multiplied by
    uint32_t tonemapper = 0;    // Tonemap.hlsl's k_tonemap_*
    uint32_t agx_look   = 0;    // Tonemap.hlsl's k_look_*
};

} // namespace Ignis
