#pragma once

#include "Ignis/Math/Math.h"
#include "Ignis/Rendering/GRI/GRIResource.h"

namespace Ignis
{

// The effects on the finished picture. The defaults leave it as it is, but for the lookup table's strength.
struct PostSettings
{
    float           temperature  = 0.0f; // white balance, -1 to 1
    float           tint         = 0.0f;
    float           contrast     = 1.0f;
    float           saturation   = 1.0f;
    Math::Vec3f     lift         = {0.0f, 0.0f, 0.0f};
    Math::Vec3f     gamma        = {1.0f, 1.0f, 1.0f};
    Math::Vec3f     gain         = {1.0f, 1.0f, 1.0f};
    float           vignette     = 0.0f;
    float           lut_strength = 1.0f; // of the scene\'s lookup table
    GRITexture2DPtr lut;                 // 3D, for the graded image; none when the scene has no table
    bool            bloom           = false;
    float           bloom_intensity = 0.04f; // the share of the image the spread light replaces
    float           bloom_scatter   = 0.7f;
};

} // namespace Ignis
