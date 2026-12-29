#pragma once

#include "Ignis/Math/Math.h"

namespace Ignis
{

// How a scene's image is developed. Plain values, so settings from several sources can be blended.
struct PostSettings
{
    float       exposure        = 0.0f; // log2 of what scene radiance is multiplied by
    uint32_t    tonemapper      = 0;    // Tonemap.hlsl's k_tonemap_*
    uint32_t    agx_look        = 0;    // Tonemap.hlsl's k_look_*
    float       temperature     = 0.0f; // white balance, -1 to 1
    float       tint            = 0.0f;
    float       contrast        = 1.0f;
    float       saturation      = 1.0f;
    Math::Vec3f lift            = {0.0f, 0.0f, 0.0f};
    Math::Vec3f gamma           = {1.0f, 1.0f, 1.0f};
    Math::Vec3f gain            = {1.0f, 1.0f, 1.0f};
    float       vignette        = 0.0f;
    float       lut_strength    = 1.0f; // of the scene\'s lookup table
    bool        bloom           = false;
    float       bloom_intensity = 0.04f; // the share of the image the spread light replaces
    float       bloom_scatter   = 0.7f;
    // An adapting view takes these over the exposure above.
    bool     auto_exposure = false;
    uint32_t metering      = 1; // histogram.hlsl's k_meter_*
    float    compensation  = 0.0f;
    float    min_ev        = 4.0f;
    float    max_ev        = 18.0f;
    float    speed_up      = 3.0f;
    float    speed_down    = 1.0f;
    float    low_percent   = 75.0f;
    float    high_percent  = 90.0f;
};

} // namespace Ignis
