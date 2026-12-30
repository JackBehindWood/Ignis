#pragma once

#include <Ignis/Foundation/Foundation.h>

namespace Ignis
{

// How every frame is exposed and tone mapped, with or without post effects. Plain values, so settings from several
// sources can be blended.
struct DevelopSettings
{
    float    exposure   = 0.0f; // log2 of what scene radiance is multiplied by
    uint32_t tonemapper = 0;    // Tonemap.hlsl's k_tonemap_*
    uint32_t agx_look   = 0;    // Tonemap.hlsl's k_look_*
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
