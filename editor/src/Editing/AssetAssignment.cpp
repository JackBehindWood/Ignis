#include "edpch.h"
#include "Editing/AssetAssignment.h"

namespace Ignis
{

const AssetKindInfo& slot_kind(AssetType type)
{
    const bool known = type == AssetType::Mesh || type == AssetType::Material || type == AssetType::ColourLut;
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

MaterialComponent own_material(const MaterialDesc& desc, AssetID albedo)
{
    MaterialComponent component;
    component.albedo_colour      = desc.albedo_colour;
    component.emissive_colour    = desc.emissive_colour;
    component.emissive_intensity = desc.emissive_intensity;
    component.roughness_factor   = desc.roughness_factor;
    component.metallic_factor    = desc.metallic_factor;
    component.alpha_cutoff       = desc.alpha_mode == AlphaMode::Mask ? desc.alpha_cutoff : 0.0f;
    component.albedo_tex         = albedo;
    component.normal_tex         = desc.normal_tex;
    component.roughness_tex      = desc.roughness_tex;
    component.metallic_tex       = desc.metallic_tex;
    component.ao_tex             = desc.ao_tex;
    component.emissive_tex       = desc.emissive_tex;
    return component;
}

} // namespace Ignis
