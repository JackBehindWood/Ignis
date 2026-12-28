#pragma once

#include "Ignis/Foundation/Vector.h"

namespace Ignis
{

// Linear RGBA of a clear sky over a dull ground, laid out as an equirectangular map with the zenith in row 0.
// `sun` bakes a fixed one in. Scenes leave it out: their sun is drawn where the directional light is.
Vector<float> make_procedural_sky(uint32_t width, uint32_t height, bool sun = true);

} // namespace Ignis
