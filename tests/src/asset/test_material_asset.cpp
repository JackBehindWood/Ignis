#include "igpch.h"
#include "doctest/doctest.h"
#include "../support/gpu.h"
#include "Ignis/Asset/AssetManager.h"
#include "Ignis/Asset/MaterialSource.h"
#include "Ignis/Scene/MaterialResolver.h"

#include <thread>

using namespace Ignis;

namespace
{

void init_assets(const Path& dir)
{
    AssetManagerConfig config;
    config.compiled_root       = dir / "compiled";
    config.asset_root          = dir;
    config.engine_shaders_root = IG_ENGINE_SHADERS_DIR;
    config.enable_file_watcher = false;
    AssetManager::get().shutdown();
    AssetManager::get().init(config);
}

SharedPtr<Material> wait_for_material(AssetID id)
{
    for (int i = 0; i < 2000; ++i)
    {
        AssetManager::get().update(100.0f);
        if (SharedPtr<Material> material = resolve_material(id))
        {
            return material;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    return nullptr;
}

} // namespace

TEST_SUITE("MaterialAsset")
{
    TEST_CASE("every_field_survives_the_source_file_and_the_cooked_binary")
    {
        IgnisTests::init_log();
        const Path dir = IgnisTests::make_temp_dir("material_roundtrip");

        MaterialDesc desc;
        desc.alpha_mode         = AlphaMode::Blend;
        desc.two_sided          = true;
        desc.alpha_cutoff       = 0.25f;
        desc.albedo_colour      = {0.1f, 0.2f, 0.3f, 0.4f};
        desc.emissive_colour    = {0.5f, 0.6f, 0.7f, 1.0f};
        desc.emissive_intensity = 3.0f;
        desc.roughness_factor   = 0.75f;
        desc.metallic_factor    = 1.0f;
        desc.albedo_tex         = AssetID(11);
        desc.emissive_tex       = AssetID(0xFFFF'FFFF'FFFF'FFF0ull);
        REQUIRE(write_material_source(dir / "a.mat", desc));

        init_assets(dir);
        const AssetID id     = AssetManager::get().import(dir / "a.mat", AssetType::Material, true);
        const auto    loaded = AssetManager::get().load_sync<AssetMaterial>(id);
        REQUIRE(loaded);

        const MaterialDesc& out = loaded->get_desc();
        CHECK(out.shader == "engine:pbr.hlsl");
        CHECK(out.alpha_mode == AlphaMode::Blend);
        CHECK(out.two_sided);
        CHECK(out.alpha_cutoff == 0.25f);
        CHECK(out.albedo_colour.a == 0.4f);
        CHECK(out.emissive_colour.g == 0.6f);
        CHECK(out.emissive_intensity == 3.0f);
        CHECK(out.roughness_factor == 0.75f);
        CHECK(out.metallic_factor == 1.0f);
        CHECK(out.albedo_tex == AssetID(11));
        CHECK_FALSE(out.normal_tex);
        CHECK(out.emissive_tex == desc.emissive_tex);
        CHECK(loaded->get_shader_source() == Path(IG_ENGINE_SHADERS_DIR) / "geometry" / "pbr.hlsl");
        AssetManager::get().shutdown();
    }

    TEST_CASE("alpha_mode_and_two_sided_pick_the_pipeline")
    {
        IgnisTests::init_renderer();
        const Path dir = IgnisTests::make_temp_dir("material_pipeline");

        MaterialDesc blend;
        blend.alpha_mode = AlphaMode::Blend;
        blend.two_sided  = true;
        REQUIRE(write_material_source(dir / "blend.mat", blend));
        MaterialDesc mask;
        mask.alpha_mode = AlphaMode::Mask;
        REQUIRE(write_material_source(dir / "mask.mat", mask));

        init_assets(dir);
        const AssetID blend_id = AssetManager::get().import(dir / "blend.mat", AssetType::Material, true);
        const AssetID mask_id  = AssetManager::get().import(dir / "mask.mat", AssetType::Material, true);

        const SharedPtr<Material> blended = wait_for_material(blend_id);
        REQUIRE(blended);
        CHECK(blended->is_transparent());
        CHECK_FALSE(blended->is_masked());
        CHECK(blended->get_raster_desc().cull_mode == GRICullMode::None);
        REQUIRE(blended->get_params_buffer());

        const SharedPtr<Material> masked = wait_for_material(mask_id);
        REQUIRE(masked);
        CHECK(masked->is_masked());
        CHECK_FALSE(masked->is_transparent());
        CHECK(masked->get_depth_pso());
        CHECK(masked->get_pbr_params().alpha_cutoff == 0.5f);
        AssetManager::get().shutdown();
    }

    TEST_CASE("an_inline_material_turns_masked_when_its_cutoff_leaves_zero")
    {
        IgnisTests::init_renderer();
        MaterialDesc   desc;
        const uint64_t key = 0x8000'0000'0000'0001ull;

        const SharedPtr<Material> opaque = resolve_inline_material(key, desc);
        REQUIRE(opaque);
        CHECK_FALSE(opaque->is_masked());

        desc.alpha_mode                  = AlphaMode::Mask;
        const SharedPtr<Material> masked = resolve_inline_material(key, desc);
        REQUIRE(masked);
        CHECK(masked->is_masked());
        CHECK(masked->get_depth_pso());
        Renderer::evict(key);
    }

    TEST_CASE("maps_saved_without_factors_keep_their_values")
    {
        IgnisTests::init_log();
        const Path dir  = IgnisTests::make_temp_dir("material_legacy_factors");
        const auto read = [&](const String& yaml)
        {
            const Path path = dir / "a.mat";
            BinaryWriter(path).write_bytes(yaml.data(), yaml.size());
            MaterialDesc desc;
            REQUIRE(read_material_source(path, desc));
            return desc;
        };

        const MaterialDesc mapped = read("shader: engine:pbr.hlsl\nroughness_tex: 5\nmetallic_tex: 6\n");
        CHECK(mapped.roughness_factor == 1.0f);
        CHECK(mapped.metallic_factor == 1.0f);

        const MaterialDesc bare = read("shader: engine:pbr.hlsl\n");
        CHECK(bare.roughness_factor == 0.5f);
        CHECK(bare.metallic_factor == 0.0f);

        const MaterialDesc saved = read("shader: engine:pbr.hlsl\nmetallic_tex: 6\nmetallic_factor: 0\n");
        CHECK(saved.metallic_factor == 0.0f);
    }

    TEST_CASE("a_shader_that_never_compiled_draws_a_placeholder_until_it_does")
    {
        IgnisTests::init_renderer();
        const Path dir    = IgnisTests::make_temp_dir("material_placeholder");
        const Path shader = dir / "broken.hlsl";
        const auto write  = [&](const String& text) { BinaryWriter(shader).write_bytes(text.data(), text.size()); };
        write("this is not a shader");

        MaterialDesc desc;
        desc.shader     = "broken.hlsl";
        desc.alpha_mode = AlphaMode::Mask;
        REQUIRE(write_material_source(dir / "a.mat", desc));
        init_assets(dir);
        const AssetID id = AssetManager::get().import(dir / "a.mat", AssetType::Material, true);

        const SharedPtr<Material> placeholder = wait_for_material(id);
        REQUIRE(placeholder);
        CHECK(placeholder->is_placeholder());
        CHECK(resolve_material(id) == placeholder);

        write(BinaryReader(Path(IG_ENGINE_SHADERS_DIR) / "geometry" / "pbr.hlsl").read_all_text());
        SharedPtr<Material> compiled = placeholder;
        for (int i = 0; i < 4000 && compiled->is_placeholder(); ++i)
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
            compiled = resolve_material(id);
        }
        CHECK_FALSE(compiled->is_placeholder());
        CHECK(compiled->is_masked());
        AssetManager::get().shutdown();
    }
}
