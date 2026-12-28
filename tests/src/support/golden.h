#pragma once

#include "scene.h"
#include "Ignis/Asset/AssetManager.h"
#include "Ignis/Asset/MaterialSource.h"
#include "Ignis/Scene/MaterialResolver.h"

#include <thread>

// The scene behind the golden frames, shared with the tests that compare shading paths on it.
namespace IgnisTests::Golden
{
using namespace Ignis;

inline constexpr uint32_t k_size = 128;

inline GRITexture2DPtr make_sky_cube()
{
    GRITexture2DDesc desc;
    desc.width = desc.height = 4;
    desc.format              = GRIPixelFormat::RGBA8Unorm;
    desc.is_cubemap          = true;
    GRITexture2DPtr cube     = RenderSystem::get_gri()->create_cubemap(desc);
    for (uint32_t face = 0; face < 6; ++face)
    {
        Vector<uint8_t> pixels;
        for (int i = 0; i < 16; ++i)
        {
            const uint8_t texel[4] = {uint8_t(40 + face * 30), uint8_t(face == 2 ? 220 : 90), uint8_t(200 - face * 25),
                                      255};
            pixels.insert(pixels.end(), texel, texel + 4);
        }
        RenderSystem::get_gri()->update_texture(cube.get(), face, 0, pixels.data(), pixels.size());
    }
    return cube;
}

struct Lighting
{
    Lighting()
    {
        const auto sky = create_shared<RenderTexture2D>(make_sky_cube(), 4u, 4u, GRIPixelFormat::RGBA8Unorm);
        Renderer::get_global_cache().set_scene_environment({sky, sky, sky});

        constexpr uint16_t k_table[2] = {0x3A66, 0x2E66};
        GRITexture2DDesc   lut;
        lut.width = lut.height = 1;
        lut.format             = GRIPixelFormat::RG16Float;
        lut.initial_data       = k_table;
        lut.initial_data_size  = sizeof(k_table);
        Renderer::get_global_cache().set_brdf_lut(
            create_shared<RenderTexture2D>(RenderSystem::get_gri()->create_texture2d(lut), 1u, 1u, lut.format));
    }
    ~Lighting()
    {
        Renderer::get_global_cache().set_scene_environment({});
        Renderer::get_global_cache().set_brdf_lut(nullptr);
    }
};

// A checkerboard whose dark squares are also see-through.
inline void write_checker_tga(const Path& path)
{
    Vector<uint8_t> bytes = {0, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 8, 0, 8, 0, 32, 0x28};
    for (int y = 0; y < 8; ++y)
    {
        for (int x = 0; x < 8; ++x)
        {
            const uint8_t v = ((x / 2 + y / 2) % 2) ? 255 : 40;
            const uint8_t a = ((x / 2 + y / 2) % 2) ? 255 : 0;
            bytes.insert(bytes.end(), {v, v, v, a});
        }
    }
    BinaryWriter(path).write_bytes(bytes.data(), bytes.size());
}

struct Materials
{
    AssetID masked;
    AssetID blended;
    Path    dir = IgnisTests::make_temp_dir("golden_frames");

    Materials()
    {
        AssetManagerConfig config;
        config.compiled_root       = dir / "compiled";
        config.asset_root          = dir;
        config.engine_shaders_root = IG_ENGINE_SHADERS_DIR;
        config.enable_file_watcher = false;
        AssetManager::get().shutdown();
        AssetManager::get().init(config);

        write_checker_tga(dir / "checker.tga");
        MaterialDesc mask;
        mask.alpha_mode = AlphaMode::Mask;
        mask.two_sided  = true;
        mask.albedo_tex = AssetManager::get().import(dir / "checker.tga", AssetType::Texture2D, true);
        REQUIRE(write_material_source(dir / "mask.mat", mask));
        MaterialDesc blend;
        blend.alpha_mode    = AlphaMode::Blend;
        blend.albedo_colour = {0.2f, 0.9f, 0.3f, 0.5f};
        REQUIRE(write_material_source(dir / "blend.mat", blend));
        masked  = AssetManager::get().import(dir / "mask.mat", AssetType::Material, true);
        blended = AssetManager::get().import(dir / "blend.mat", AssetType::Material, true);

        wait_for(masked, mask);
        wait_for(blended, blend);
    }
    ~Materials()
    {
        Renderer::evict(static_cast<uint64_t>(masked));
        Renderer::evict(static_cast<uint64_t>(blended));
        AssetManager::get().shutdown();
    }

    static void wait_for(AssetID id, const MaterialDesc& desc)
    {
        for (int i = 0; i < 2000; ++i)
        {
            AssetManager::get().update(100.0f);
            if (request_material_textures(desc) && resolve_material(id))
            {
                return;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
        FAIL("material did not load");
    }
};

inline void build_scene(Scene& scene, const Materials& materials)
{
    IgnisTests::add_shape(scene, PrimitiveShape::Cube, {0.0f, -0.1f, 0.0f}, {8.0f, 0.2f, 8.0f})
        .get_component<MaterialComponent>()
        .albedo_colour = {0.35f, 0.35f, 0.35f, 1.0f};

    auto& metal = IgnisTests::add_shape(scene, PrimitiveShape::Sphere, {-1.4f, 0.7f, 0.0f}, {1.2f, 1.2f, 1.2f})
                      .get_component<MaterialComponent>();
    metal.metallic_factor  = 1.0f;
    metal.roughness_factor = 0.3f;
    metal.albedo_colour    = {0.9f, 0.7f, 0.3f, 1.0f};

    IgnisTests::add_shape(scene, PrimitiveShape::Cube, {0.2f, 1.1f, 0.3f}, {1.2f, 0.1f, 1.2f})
        .get_component<MaterialComponent>()
        .material_id = materials.masked;
    IgnisTests::add_shape(scene, PrimitiveShape::Sphere, {1.5f, 0.7f, -0.6f})
        .get_component<MaterialComponent>()
        .material_id = materials.blended;

    scene.create_entity("sky").add_component<SkyComponent>().type = SkyType::HDRI;
    auto& post = scene.create_entity("post").add_component<PostProcessComponent>();
    post.ev100 = Photometry::ev100_from_legacy_exposure(-1.5f);
    post.bloom = false;

    Entity lamp = scene.create_entity("sun");
    auto&  sun  = lamp.add_component<DirectionalLightComponent>();
    IgnisTests::aim(lamp, {-0.3f, -0.8f, 0.5f});
    sun.intensity = Photometry::legacy_lux(1.5f);

    Entity spot                                       = scene.create_entity("spot");
    spot.add_component<TransformComponent>().position = {2.0f, 3.0f, -1.0f};
    auto& spot_light                                  = spot.add_component<SpotLightComponent>();
    IgnisTests::aim(spot, {-0.5f, -0.8f, 0.3f});
    spot_light.color     = {0.4f, 0.6f, 1.0f};
    spot_light.intensity = Photometry::legacy_spot_lumens(12.0f);

    Entity point                                       = scene.create_entity("point");
    point.add_component<TransformComponent>().position = {-1.0f, 2.2f, -1.2f};
    auto& point_light                                  = point.add_component<PointLightComponent>();
    point_light.color                                  = {1.0f, 0.5f, 0.3f};
    point_light.intensity                              = Photometry::legacy_point_lumens(6.0f);
}

// Several lights of each type, shadowed and not, so a wrong stride or index changes the image.
inline void add_more_lights(Scene& scene)
{
    Entity lamp = scene.create_entity("fill");
    auto&  fill = lamp.add_component<DirectionalLightComponent>();
    IgnisTests::aim(lamp, {0.7f, -0.5f, 0.2f});
    fill.color        = {0.3f, 0.5f, 1.0f};
    fill.intensity    = Photometry::legacy_lux(0.6f);
    fill.cast_shadows = false;

    const auto add_point = [&](Math::Vec3f position, Math::Vec3f color, bool shadows)
    {
        Entity entity                                       = scene.create_entity("point");
        entity.add_component<TransformComponent>().position = position;
        auto& light                                         = entity.add_component<PointLightComponent>();
        light.color                                         = color;
        light.intensity                                     = Photometry::legacy_point_lumens(4.0f);
        light.radius                                        = 6.0f;
        light.cast_shadows                                  = shadows;
    };
    add_point({1.8f, 1.6f, 1.2f}, {0.2f, 1.0f, 0.4f}, true);
    add_point({0.0f, 0.5f, -2.0f}, {1.0f, 0.2f, 0.9f}, false);

    const auto add_spot = [&](Math::Vec3f position, Math::Vec3f direction, Math::Vec3f color, bool shadows)
    {
        Entity entity                                       = scene.create_entity("spot");
        entity.add_component<TransformComponent>().position = position;
        auto& light                                         = entity.add_component<SpotLightComponent>();
        IgnisTests::aim(entity, direction);
        light.color            = color;
        light.intensity        = Photometry::legacy_spot_lumens(15.0f);
        light.inner_cone_angle = 15.0f;
        light.outer_cone_angle = 30.0f;
        light.cast_shadows     = shadows;
    };
    add_spot({-2.5f, 3.0f, -1.0f}, {0.5f, -0.8f, 0.3f}, {1.0f, 0.9f, 0.2f}, true);
    add_spot({0.0f, 3.5f, -2.0f}, {0.0f, -0.85f, 0.5f}, {0.3f, 1.0f, 1.0f}, false);
}

} // namespace IgnisTests::Golden
