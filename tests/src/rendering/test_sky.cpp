#include "igpch.h"
#include "doctest/doctest.h"
#include "../support/scene.h"
#include "Ignis/Rendering/Resources/RenderTexture2D.h"

using namespace Ignis;

namespace
{

// A scene environment with a flat colour per face: red says which face, in steps of 40 from +X.
struct FaceSky
{
    explicit FaceSky(uint8_t step)
    {
        IgnisTests::init_renderer();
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
                const uint8_t texel[4] = {static_cast<uint8_t>(face * step), 0, 0, 255};
                pixels.insert(pixels.end(), texel, texel + 4);
            }
            RenderSystem::get_gri()->update_texture(cube.get(), face, 0, pixels.data(), pixels.size());
        }
        const auto sky = create_shared<RenderTexture2D>(cube, 4u, 4u, desc.format);
        Renderer::get_global_cache().set_scene_environment({sky, sky, sky});
    }
    ~FaceSky()
    {
        Renderer::get_global_cache().set_scene_environment({});
    }
};

float red_ahead(Scene& scene, Math::Vec3f forward)
{
    return IgnisTests::render(scene, IgnisTests::look_from({}, forward), 64).at(0.0f, 0.0f).x;
}

// What the middle of a sphere shows of the sky behind a camera on the given side.
float red_off_sphere(Scene& scene, float eye_z)
{
    return IgnisTests::render(scene, IgnisTests::look_from({0.0f, 0.0f, eye_z}), 64).at(0.0f, 0.0f).x;
}

} // namespace

TEST_SUITE("Sky")
{
    TEST_CASE("a_sky_without_an_environment_is_black")
    {
        const FaceSky         faces(40);
        const auto            sky_maps = Renderer::get_global_cache().get_scene_environment();
        const EnvironmentMaps previous = Renderer::get_global_cache().get_default_environment();
        Renderer::get_global_cache().set_default_environment(sky_maps);

        Scene scene;
        scene.create_entity("sky").add_component<SkyComponent>().type = SkyType::HDRI;
        const Math::Vec3f behind                                      = {0.0f, 0.0f, -1.0f};

        Renderer::get_global_cache().set_no_scene_environment();
        CHECK(red_ahead(scene, behind) == 0.0f);
        Renderer::get_global_cache().set_scene_environment({});
        CHECK(red_ahead(scene, behind) > 0.0f);

        Renderer::get_global_cache().set_default_environment(previous);
    }

    TEST_CASE("an_hdr_sky_turns_with_the_yaw_of_its_entity")
    {
        const FaceSky faces(40);
        Scene         scene;
        Entity        sky           = scene.create_entity("sky");
        auto&         hdri          = sky.add_component<SkyComponent>();
        hdri.type                   = SkyType::HDRI;
        hdri.environment            = "any.hdr";
        auto&             transform = sky.add_component<TransformComponent>();
        const Math::Vec3f ahead     = {0.0f, 0.0f, 1.0f};
        const float       plus_z    = red_ahead(scene, ahead);
        const float       minus_z   = red_ahead(scene, {0.0f, 0.0f, -1.0f});
        const float       minus_x   = red_ahead(scene, {-1.0f, 0.0f, 0.0f});

        transform.rotation = Math::Quatf::from_axis_angle({0.0f, 1.0f, 0.0f}, Math::pi);
        CHECK(red_ahead(scene, ahead) == minus_z);

        // Whichever way a quarter turn goes, it brings in a side face; the yaw of forward says which.
        transform.rotation = Math::Quatf::from_axis_angle({0.0f, 1.0f, 0.0f}, -Math::pi * 0.5f);
        REQUIRE(transform.rotation.rotate(ahead).x == doctest::Approx(1.0f));
        CHECK(red_ahead(scene, ahead) == minus_x);
        CHECK(red_ahead(scene, ahead) != plus_z);
    }

    TEST_CASE("an_hdr_skys_yaw_turns_reflections_and_image_based_light")
    {
        const FaceSky      faces(40);
        constexpr uint16_t k_table[2] = {0x3A66, 0x0000};
        GRITexture2DDesc   lut;
        lut.width = lut.height = 1;
        lut.format             = GRIPixelFormat::RG16Float;
        lut.initial_data       = k_table;
        lut.initial_data_size  = sizeof(k_table);
        Renderer::get_global_cache().set_brdf_lut(
            create_shared<RenderTexture2D>(RenderSystem::get_gri()->create_texture2d(lut), 1u, 1u, lut.format));

        for (const float metallic : {1.0f, 0.0f})
        {
            INFO("metallic " << metallic);
            Scene  scene;
            Entity sky       = scene.create_entity("sky");
            auto&  hdri      = sky.add_component<SkyComponent>();
            hdri.type        = SkyType::HDRI;
            hdri.environment = "any.hdr";
            auto& transform  = sky.add_component<TransformComponent>();
            auto& material   = IgnisTests::add_shape(scene, PrimitiveShape::Sphere).get_component<MaterialComponent>();
            material.metallic_factor  = metallic;
            material.roughness_factor = metallic > 0.0f ? 0.0f : 1.0f;

            const float facing_minus_z = red_off_sphere(scene, -3.0f);
            const float facing_plus_z  = red_off_sphere(scene, 3.0f);
            REQUIRE(facing_minus_z > facing_plus_z);

            transform.rotation = Math::Quatf::from_axis_angle({0.0f, 1.0f, 0.0f}, Math::pi);
            CHECK(red_off_sphere(scene, -3.0f) == doctest::Approx(facing_plus_z).epsilon(0.02));
        }
        Renderer::get_global_cache().set_brdf_lut(nullptr);
    }

    TEST_CASE("each_scene_is_lit_by_its_own_sky")
    {
        IgnisTests::init_renderer();
        GlobalEngineCache& cache = Renderer::get_global_cache();
        const auto         solid = [](uint8_t red, uint8_t green)
        {
            GRITexture2DDesc desc;
            desc.width = desc.height = 4;
            desc.format              = GRIPixelFormat::RGBA8Unorm;
            desc.is_cubemap          = true;
            GRITexture2DPtr cube     = RenderSystem::get_gri()->create_cubemap(desc);
            Vector<uint8_t> pixels;
            for (int i = 0; i < 16; ++i)
            {
                const uint8_t texel[4] = {red, green, 0, 255};
                pixels.insert(pixels.end(), texel, texel + 4);
            }
            for (uint32_t face = 0; face < 6; ++face)
            {
                RenderSystem::get_gri()->update_texture(cube.get(), face, 0, pixels.data(), pixels.size());
            }
            const auto maps = create_shared<RenderTexture2D>(cube, 4u, 4u, desc.format);
            return EnvironmentMaps{maps, maps, maps};
        };
        cache.environments().set("red.hdr", solid(200, 0));
        cache.environments().set("green.hdr", solid(0, 200));

        const auto seen = [](const char* environment)
        {
            Scene scene;
            auto& sky       = scene.create_entity("sky").add_component<SkyComponent>();
            sky.type        = SkyType::HDRI;
            sky.environment = environment;
            return IgnisTests::render(scene, IgnisTests::look_from({}, {0.0f, 0.0f, 1.0f}), 16).at(0.0f, 0.0f);
        };
        const Math::Vec3f red = seen("red.hdr");
        CHECK(red.x > 100.0f);
        CHECK(red.y < 40.0f);
        const Math::Vec3f green = seen("green.hdr");
        CHECK(green.y > 100.0f);
        CHECK(green.x < 40.0f);
        // Again, so that neither took the other's place.
        CHECK(seen("red.hdr") == red);
        cache.environments().clear();
    }

    TEST_CASE("a_tint_colours_the_sky_and_its_light")
    {
        IgnisTests::init_renderer();
        GlobalEngineCache& cache = Renderer::get_global_cache();
        GRITexture2DDesc   desc;
        desc.width = desc.height   = 4;
        desc.format                = GRIPixelFormat::RGBA8Unorm;
        desc.is_cubemap            = true;
        GRITexture2DPtr       cube = RenderSystem::get_gri()->create_cubemap(desc);
        const Vector<uint8_t> grey(16 * 4, 128);
        for (uint32_t face = 0; face < 6; ++face)
        {
            RenderSystem::get_gri()->update_texture(cube.get(), face, 0, grey.data(), grey.size());
        }
        const auto maps = create_shared<RenderTexture2D>(cube, 4u, 4u, desc.format);
        cache.set_scene_environment({maps, maps, maps});

        Scene scene;
        auto& sky                     = scene.create_entity("sky").add_component<SkyComponent>();
        sky.type                      = SkyType::HDRI;
        sky.tint                      = {1.0f, 0.25f, 0.0f};
        Entity                  ball  = IgnisTests::add_shape(scene, PrimitiveShape::Sphere);
        const IgnisTests::Image image = IgnisTests::render(scene, IgnisTests::look_from({0.0f, 0.0f, -3.0f}), 64);
        for (const Math::Vec3f seen : {image.at(0.95f, 0.95f), image.at(0.0f, 0.0f)})
        {
            CHECK(seen.x > 40.0f);
            CHECK(seen.y < seen.x - 20.0f);
            CHECK(seen.z < 8.0f);
        }
        cache.set_scene_environment({});
    }

    TEST_CASE("the_registry_keeps_skies_in_use_and_two_more")
    {
        EnvironmentRegistry registry;
        for (const char* key : {"a", "b", "c", "d", "e"})
        {
            registry.set(key, {});
        }
        // a is drawn every frame; the rest are left, b longest.
        for (int frame = 0; frame < 10; ++frame)
        {
            registry.advance_frame();
            CHECK(registry.find("a"));
        }
        registry.trim();
        CHECK(registry.find("a"));
        CHECK_FALSE(registry.find("b"));
        CHECK_FALSE(registry.find("c"));
        CHECK(registry.find("d"));
        CHECK(registry.find("e"));

        // The sky without a file, which hosts and tests install, stays.
        registry.set("", {});
        for (int frame = 0; frame < 10; ++frame)
        {
            registry.advance_frame();
        }
        for (const char* key : {"f", "g", "h"})
        {
            registry.set(key, {});
        }
        CHECK(registry.find(""));
    }
}
