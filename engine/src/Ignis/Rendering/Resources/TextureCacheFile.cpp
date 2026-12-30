#include "igpch.h"
#include "TextureCacheFile.h"

#include "Ignis/Foundation/BinaryStream.h"
#include "Ignis/Rendering/Core/RenderSystem.h"

namespace Ignis
{

namespace
{

constexpr uint8_t k_magic[5] = {'I', 'G', 'T', 'C', 1};

uint32_t face_count(const GRITexture2DDesc& desc)
{
    return desc.is_cubemap ? 6u : 1u;
}

} // namespace

bool save_textures(const Path& file, uint64_t key, const Vector<GRITexture2D*>& textures,
                   const Vector<GRITexture2DDesc>& descs)
{
    IG_CORE_ASSERT(textures.size() == descs.size(), "save_textures: one description per texture");
    Filesystem::create_directories(file.parent_path());
    const Path tmp = file.string() + ".tmp";
    {
        BinaryWriter w(tmp);
        if (!w.is_open())
        {
            return false;
        }
        w.write_bytes(k_magic, sizeof(k_magic));
        w.write_u64(key);
        Vector<uint8_t> pixels;
        for (size_t i = 0; i < textures.size(); ++i)
        {
            for (uint32_t mip = 0; mip < descs[i].num_mip_levels; ++mip)
            {
                for (uint32_t face = 0; face < face_count(descs[i]); ++face)
                {
                    RenderSystem::get_gri()->read_texture_sync(textures[i], face, mip, pixels);
                    w.write_u32(static_cast<uint32_t>(pixels.size()));
                    w.write_bytes(pixels.data(), pixels.size());
                }
            }
        }
        if (!w.good())
        {
            return false;
        }
    }
    std::error_code ec;
    Filesystem::rename(tmp, file, ec);
    return !ec;
}

Vector<GRITexture2DPtr> load_textures(const Path& file, uint64_t key, const Vector<GRITexture2DDesc>& descs)
{
    BinaryReader r(file);
    if (!r.is_open())
    {
        return {};
    }
    uint8_t magic[sizeof(k_magic)] = {};
    r.read_bytes(magic, sizeof(magic));
    if (!r.good() || std::memcmp(magic, k_magic, sizeof(magic)) != 0 || r.read_u64() != key)
    {
        return {};
    }

    GRI*                    gri = RenderSystem::get_gri();
    Vector<GRITexture2DPtr> result;
    Vector<uint8_t>         pixels;
    for (const GRITexture2DDesc& desc : descs)
    {
        GRITexture2DPtr texture = desc.is_cubemap ? gri->create_cubemap(desc) : gri->create_texture2d(desc);
        for (uint32_t mip = 0; mip < desc.num_mip_levels; ++mip)
        {
            for (uint32_t face = 0; face < face_count(desc); ++face)
            {
                const uint32_t size   = r.read_u32();
                const uint32_t width  = Math::max(1u, desc.width >> mip);
                const uint32_t height = Math::max(1u, desc.height >> mip);
                if (!r.good() || size != width * height * bytes_per_texel(desc.format))
                {
                    return {};
                }
                pixels.resize(size);
                r.read_bytes(pixels.data(), size);
                if (!r.good())
                {
                    return {};
                }
                gri->update_texture(texture.get(), face, mip, pixels.data(), size);
            }
        }
        result.push_back(std::move(texture));
    }
    return result;
}

} // namespace Ignis
