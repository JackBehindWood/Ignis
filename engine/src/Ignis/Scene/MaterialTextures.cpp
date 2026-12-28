#include "igpch.h"
#include "MaterialTextures.h"

#include "Ignis/Rendering/Core/RenderSystem.h"

namespace Ignis
{

SharedPtr<RenderTexture2D> get_or_upload_texture(AssetID id, const AssetTexture2D& asset,
                                                 TextureColourSpace colour_space)
{
    RenderResourceCache& cache = Renderer::get_resource_cache();
    const uint64_t       key   = texture_cache_key(static_cast<uint64_t>(id), colour_space == TextureColourSpace::Srgb);
    if (SharedPtr<RenderTexture2D> cached = cache.find_texture(key))
    {
        return cached;
    }

    GRITexture2DDesc desc;
    desc.width             = asset.get_width();
    desc.height            = asset.get_height();
    desc.num_mip_levels    = mip_count(desc.width, desc.height);
    desc.format            = texture_format(static_cast<GRIPixelFormat>(asset.get_format()), colour_space);
    desc.initial_data      = asset.get_pixels().data();
    desc.initial_data_size = asset.get_pixels().size();
    GRITexture2DPtr gri    = RenderSystem::get_gri()->create_texture2d(desc);
    if (!gri)
    {
        return nullptr;
    }
    RenderSystem::get_gri()->generate_mips(gri.get());

    auto texture = create_shared<RenderTexture2D>(std::move(gri), desc.width, desc.height, desc.format);
    cache.register_texture(key, texture);
    return texture;
}

} // namespace Ignis
