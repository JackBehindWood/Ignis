#pragma once

#include "Ignis/Asset/AssetMaterial.h"
#include "Ignis/Rendering/Materials/Material.h"

namespace Ignis
{

struct MaterialComponent;

MaterialDesc to_material_desc(const MaterialComponent& component);

// The resource cache key of the material an entity draws with.
uint64_t material_cache_key(const MaterialComponent& component, UUID entity);

// Defines a material's colour shaders are compiled with.
Vector<Pair<String, String>> material_defines(const MaterialDesc& desc);

// False while a texture is still loading, after asking for it.
bool request_material_textures(const MaterialDesc& desc);

// Textures still loading resolve to the slot's default, so call again each frame.
PBRMaterialParams build_material_params(const MaterialDesc& desc);

// Builds or updates the cached PBR material for an inline (component) description.
SharedPtr<Material> resolve_inline_material(uint64_t key, const MaterialDesc& desc);

// The same for a .mat asset. Null while the asset or its shaders are still loading.
SharedPtr<Material> resolve_material(AssetID id);

} // namespace Ignis
