#pragma once

#include "Ignis/Rendering/Materials/Material.h"
#include "Ignis/Rendering/Resources/RenderMesh.h"
#include "Ignis/Rendering/Resources/RenderTexture2D.h"

namespace Ignis
{
// One asset can be resident twice, once per colour space.
constexpr uint64_t texture_cache_key(uint64_t asset_id, bool srgb)
{
    constexpr uint64_t k_srgb_salt = 0x9E37'79B9'7F4A'7C15ull;
    return srgb ? asset_id ^ k_srgb_salt : asset_id;
}

class RenderResourceCache
{
public:
    uint16_t register_mesh(uint64_t key, SharedPtr<RenderMesh>);
    uint16_t register_texture(uint64_t key, SharedPtr<RenderTexture2D>);
    uint16_t register_material(uint64_t key, SharedPtr<Material>);

    SharedPtr<RenderMesh>      find_mesh(uint64_t key) const;
    SharedPtr<RenderTexture2D> find_texture(uint64_t key) const;
    SharedPtr<Material>        find_material(uint64_t key) const;

    uint16_t find_mesh_id(uint64_t key) const;
    uint16_t find_material_id(uint64_t key) const;

    void evict(uint64_t key);
    void clear();
    void clear_materials();

    // Changes whenever a key starts to mean something else.
    uint64_t revision() const
    {
        return m_revision;
    }

private:
    uint64_t                  m_revision   = 0;
    static constexpr uint16_t k_invalid_id = 0xFFFFu;

    struct MeshEntry
    {
        SharedPtr<RenderMesh> resource;
        uint16_t              id = k_invalid_id;
    };
    struct TextureEntry
    {
        SharedPtr<RenderTexture2D> resource;
        uint16_t                   id = k_invalid_id;
    };
    struct MaterialEntry
    {
        SharedPtr<Material> resource;
        uint16_t            id = k_invalid_id;
    };

    UnorderedMap<uint64_t, MeshEntry>     m_meshes;
    UnorderedMap<uint64_t, TextureEntry>  m_textures;
    UnorderedMap<uint64_t, MaterialEntry> m_materials;

    uint16_t m_next_mesh_id     = 0;
    uint16_t m_next_texture_id  = 0;
    uint16_t m_next_material_id = 0;
};
} // namespace Ignis
