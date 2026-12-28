#pragma once

#include "Ignis/Rendering/Resources/RenderTexture2D.h"
#include "Ignis/Asset/AssetTexture2D.h"

namespace Ignis
{

enum class TextureColourSpace : uint8_t
{
    Linear,
    Srgb,
};

enum class MaterialTextureSlot : uint8_t
{
    Albedo,
    Normal,
    Roughness,
    Metallic,
    AmbientOcclusion,
    Emissive,
};

// The slot that samples a texture decides how its bytes are read, so cooked assets carry no colour space.
constexpr TextureColourSpace colour_space_of(MaterialTextureSlot slot)
{
    return slot == MaterialTextureSlot::Albedo || slot == MaterialTextureSlot::Emissive ? TextureColourSpace::Srgb
                                                                                        : TextureColourSpace::Linear;
}

constexpr GRIPixelFormat texture_format(GRIPixelFormat stored, TextureColourSpace colour_space)
{
    return stored == GRIPixelFormat::RGBA8Unorm && colour_space == TextureColourSpace::Srgb
               ? GRIPixelFormat::RGBA8Unorm_sRGB
               : stored;
}

constexpr uint32_t mip_count(uint32_t width, uint32_t height)
{
    uint32_t count = 1;
    for (uint32_t size = width > height ? width : height; size > 1; size >>= 1)
    {
        ++count;
    }
    return count;
}

// Returns the cached GPU texture for this asset and colour space, uploading it with a full mip chain on first use.
SharedPtr<RenderTexture2D> get_or_upload_texture(AssetID id, const AssetTexture2D& asset,
                                                 TextureColourSpace colour_space);

} // namespace Ignis
