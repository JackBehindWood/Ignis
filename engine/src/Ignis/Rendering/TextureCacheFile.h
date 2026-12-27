#pragma once

#include "Ignis/Foundation/Filesystem.h"
#include "Ignis/Rendering/GRI/GRIResource.h"
#include "Ignis/Rendering/GRI/GRIDefinitions.h"

namespace Ignis
{

// GPU textures with every face and mip, stored so that a bake can be skipped while `key` stays the same.
bool save_textures(const Path& file, uint64_t key, const Vector<GRITexture2D*>& textures,
                   const Vector<GRITexture2DDesc>& descs);

// Empty unless the file holds exactly these textures under this key.
Vector<GRITexture2DPtr> load_textures(const Path& file, uint64_t key, const Vector<GRITexture2DDesc>& descs);

} // namespace Ignis
