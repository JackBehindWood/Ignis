#pragma once

#include "Ignis/Math/Math.h"

namespace Ignis
{

struct PhotoSun
{
    Math::Vec3f direction;  // towards it, in the picture's frame
    Math::Vec3f irradiance; // per channel, facing it, of a sky worth one nit per unit of the picture
};

// Finds the sun in an equirectangular picture of RGBA floats and paints it out with the sky around it. Leaves the
// picture alone and finds none where nothing small stands far above the rest, as under cloud.
Optional<PhotoSun> take_photo_sun(float* rgba, uint32_t width, uint32_t height);

} // namespace Ignis
