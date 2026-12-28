#pragma once

#include <Ignis.h>

namespace Ignis
{

// Writes BGRA8 pixels as an opaque PNG, creating the folder.
bool write_png_bgra(const Path& file, const Vector<uint8_t>& bgra, uint32_t width, uint32_t height);

} // namespace Ignis
