#pragma once

#include "Ignis/Asset/AssetMaterial.h"
#include "Ignis/Rendering/Material.h"

namespace Ignis
{

struct MaterialComponent;

MaterialDesc to_material_desc(const MaterialComponent& component);

// Textures still loading resolve to the slot's default, so call again each frame.
PBRMaterialParams build_material_params(const MaterialDesc& desc);

// Builds or updates the cached PBR material for an inline (component) description.
SharedPtr<Material> resolve_inline_material(uint64_t key, const MaterialDesc& desc);

// The same for a .mat asset. Null while the asset or its shaders are still loading.
SharedPtr<Material> resolve_material(AssetID id);

} // namespace Ignis
