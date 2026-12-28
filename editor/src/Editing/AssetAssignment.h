#pragma once

#include "Assets/AssetKind.h"
#include "Assets/Browser/AssetDragPayload.h"
#include <Ignis/Asset/AssetMaterial.h>
#include <Ignis/Scene/Components/Components.h>

namespace Ignis
{

// The inspector's asset slots take meshes, materials and textures.
const AssetKindInfo& slot_kind(AssetType type);
bool                 fits_slot(const AssetDragPayload& payload, AssetType type);

void set_material_slot(Vector<AssetID>& materials, size_t slot_count, size_t index, AssetID id);

// Slots belong to a mesh, so they are replaced with it.
void replace_material_slots(MeshRendererComponent& renderer, AssetID mesh_before,
                            const Function<Vector<AssetID>(AssetID)>& import_materials);

// An inline copy of a material asset, so one entity can differ without changing the file.
MaterialComponent own_material(const MaterialDesc& desc, AssetID albedo);

} // namespace Ignis
