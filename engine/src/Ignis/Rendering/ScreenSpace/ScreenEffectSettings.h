#pragma once

namespace Ignis
{

// The scene's screen space effects. Plain values, so settings from several sources can be blended.
struct ScreenEffectSettings
{
    bool  ambient_occlusion = false;
    float ao_intensity      = 1.0f;
    float ao_radius         = 1.0f; // metres
    float ao_direct         = 0.0f; // how much it darkens direct light too

    bool  gi           = false;
    float gi_intensity = 1.0f;
    float gi_distance  = 4.0f; // metres

    bool any() const
    {
        return ambient_occlusion || gi;
    }
};

} // namespace Ignis
