#include "edpch.h"
#include "Editing/AssetAssignment.h"

namespace Ignis
{

const AssetKindInfo& slot_kind(AssetType type)
{
    const bool known = type == AssetType::Mesh || type == AssetType::Material;
    return asset_kind_info(known ? asset_kind_for(type) : AssetKind::Texture);
}

bool fits_slot(const AssetDragPayload& payload, AssetType type)
{
    return payload.count > 0 && payload.items[0].kind == slot_kind(type).kind;
}

void set_material_slot(Vector<AssetID>& materials, size_t slot_count, size_t index, AssetID id)
{
    materials.resize(std::max(materials.size(), slot_count), AssetID{0});
    materials[index] = id;
}

void replace_material_slots(MeshRendererComponent& renderer, AssetID mesh_before,
                            const Function<Vector<AssetID>(AssetID)>& import_materials)
{
    if (renderer.mesh_id != mesh_before)
    {
        renderer.materials = import_materials(renderer.mesh_id);
    }
}

} // namespace Ignis
