#pragma once

namespace Ignis
{

// The scene's screen space effects. Plain values, so settings from several sources can be blended.
// How finely the effects trace.
struct ScreenSampling
{
    uint32_t scale;            // full pixels to a traced one, each way, of occlusion and bounce
    uint32_t reflection_scale; // and of reflections
    uint32_t slices;           // of the occlusion march
    uint32_t steps;            // a slice, and with bounce light
    uint32_t gi_steps;         // more reach further and miss less of what is small
    uint32_t iterations;       // the longest a reflection ray searches
};

struct ScreenEffectSettings
{
    bool  ambient_occlusion = false;
    float ao_intensity      = 1.0f;
    float ao_radius         = 1.0f; // metres
    float ao_direct         = 0.0f; // how much it darkens direct light too

    bool  gi           = false;
    float gi_intensity = 1.0f;
    float gi_distance  = 4.0f; // metres

    bool  reflections       = false;
    float ssr_intensity     = 1.0f;
    float ssr_max_roughness = 0.6f;
    float ssr_distance      = 30.0f; // metres
    float ssr_thickness     = 0.2f;

    bool any() const
    {
        return ambient_occlusion || gi || reflections;
    }

    // Bounce light and reflections take their light from the last lit frame.
    bool reads_lit_colour() const
    {
        return gi || reflections;
    }
};

} // namespace Ignis
