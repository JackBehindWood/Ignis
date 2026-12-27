#pragma once

#include "Ignis/Asset/AssetMaterial.h"

namespace Ignis
{

// The YAML form of a .mat file.
bool read_material_source(const Path& path, MaterialDesc& out);
bool write_material_source(const Path& path, const MaterialDesc& desc);

} // namespace Ignis
