#include "igpch.h"
#include "doctest/doctest.h"
#include "../support/gpu.h"
#include "Ignis/Scene/MaterialTextures.h"

using namespace Ignis;

TEST_SUITE("MaterialTextures")
{
    TEST_CASE("only_colour_slots_are_srgb")
    {
        CHECK(colour_space_of(MaterialTextureSlot::Albedo) == TextureColourSpace::Srgb);
        CHECK(colour_space_of(MaterialTextureSlot::Emissive) == TextureColourSpace::Srgb);
        for (const MaterialTextureSlot slot : {MaterialTextureSlot::Normal, MaterialTextureSlot::Roughness,
                                               MaterialTextureSlot::Metallic, MaterialTextureSlot::AmbientOcclusion})
        {
            CHECK(colour_space_of(slot) == TextureColourSpace::Linear);
        }
    }

    TEST_CASE("mip_count_reaches_one_texel")
    {
        CHECK(mip_count(1, 1) == 1);
        CHECK(mip_count(2, 2) == 2);
        CHECK(mip_count(1024, 16) == 11);
        CHECK(mip_count(5, 3) == 3);
    }

    TEST_CASE("srgb_mips_are_filtered_in_linear_space")
    {
        IgnisTests::init_gpu();
        const Vector<uint8_t> checker = {0, 0, 0, 255, 255, 255, 255, 255, 255, 255, 255, 255, 0, 0, 0, 255};
        const AssetID         id      = UUID::create();
        const AssetTexture2D  asset(id, AssetPixelFormat::RGBA8Unorm, 2, 2, checker);

        const SharedPtr<RenderTexture2D> linear = get_or_upload_texture(id, asset, TextureColourSpace::Linear);
        const SharedPtr<RenderTexture2D> srgb   = get_or_upload_texture(id, asset, TextureColourSpace::Srgb);
        REQUIRE(linear);
        REQUIRE(srgb);
        CHECK(linear != srgb);
        CHECK(get_or_upload_texture(id, asset, TextureColourSpace::Srgb) == srgb);

        Vector<uint8_t> texel;
        RenderSystem::get_gri()->read_texture_sync(linear->get_texture(), 0, 1, texel);
        CHECK(texel[0] == doctest::Approx(128).epsilon(0.02));
        RenderSystem::get_gri()->read_texture_sync(srgb->get_texture(), 0, 1, texel);
        CHECK(texel[0] == doctest::Approx(188).epsilon(0.02));

        Renderer::evict(static_cast<uint64_t>(id));
        CHECK_FALSE(Renderer::get_resource_cache().find_texture(texture_cache_key(static_cast<uint64_t>(id), true)));
    }
}
