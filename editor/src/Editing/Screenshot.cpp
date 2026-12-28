#include <Ignis.h>
#include "Editing/Screenshot.h"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STB_IMAGE_WRITE_STATIC
#include <stb/stb_image_write.h>

namespace Ignis
{

bool write_png_bgra(const Path& file, const Vector<uint8_t>& bgra, uint32_t width, uint32_t height)
{
    if (width == 0 || height == 0 || bgra.size() < static_cast<size_t>(width) * height * 4)
    {
        return false;
    }
    Vector<uint8_t> rgba(static_cast<size_t>(width) * height * 4);
    for (size_t i = 0; i < rgba.size(); i += 4)
    {
        rgba[i]     = bgra[i + 2];
        rgba[i + 1] = bgra[i + 1];
        rgba[i + 2] = bgra[i];
        rgba[i + 3] = 255;
    }
    Filesystem::create_directories(file.parent_path());
    return stbi_write_png(file.string().c_str(), static_cast<int>(width), static_cast<int>(height), 4, rgba.data(),
                          static_cast<int>(width) * 4) != 0;
}

} // namespace Ignis
