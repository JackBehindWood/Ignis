#pragma once

#include "Ignis/Math/Photometry.h"
#include "Ignis/Asset/Asset.h"
#include "Ignis/Math/LinearColour.h"

namespace Ignis
{

enum class AlphaMode : uint8_t
{
    Opaque,
    Mask,
    Blend,
};

// Everything a material renders with. Colours are sRGB, as authored.
struct MaterialDesc
{
    String             shader             = "engine:pbr.hlsl"; // "engine:<name>" or relative to the asset root
    String             vertex_layout      = "standard_mesh";
    AlphaMode          alpha_mode         = AlphaMode::Opaque;
    bool               two_sided          = false;
    float              alpha_cutoff       = 0.5f;
    Math::LinearColour albedo_colour      = {1.0f, 1.0f, 1.0f, 1.0f};
    Math::LinearColour emissive_colour    = {0.0f, 0.0f, 0.0f, 0.0f};
    float              emissive_intensity = Photometry::k_legacy_scale; // nits
    float              roughness_factor   = 0.5f;
    float              metallic_factor    = 0.0f;
    AssetID            albedo_tex;
    AssetID            normal_tex;
    AssetID            roughness_tex;
    AssetID            metallic_tex;
    AssetID            ao_tex;
    AssetID            emissive_tex;
};

// Maps saved without a factor predate the factors: they keep their values, as glTF's default of 1 would.
template <typename Material>
void open_unsaved_factors(Material& material, bool has_roughness, bool has_metallic)
{
    if (!has_roughness && material.roughness_tex)
    {
        material.roughness_factor = 1.0f;
    }
    if (!has_metallic && material.metallic_tex)
    {
        material.metallic_factor = 1.0f;
    }
}

class AssetMaterial : public Asset
{
public:
    AssetMaterial(AssetID id, MaterialDesc desc, Path shader_source)
        : m_desc(std::move(desc)),
          m_shader_source(std::move(shader_source))
    {
        m_id = id;
    }

    const MaterialDesc& get_desc() const
    {
        return m_desc;
    }
    // Live edits from the Material Editor; write_material_source persists them.
    void set_desc(MaterialDesc desc)
    {
        m_desc = std::move(desc);
    }
    const Path& get_shader_source() const
    {
        return m_shader_source;
    }

    static AssetType static_type()
    {
        return AssetType::Material;
    }

private:
    MaterialDesc m_desc;
    Path         m_shader_source;
};

} // namespace Ignis
