#include "igpch.h"
#include "doctest/doctest.h"
#include "../support/scene.h"
#include "../support/atmosphere.h"
#include "Ignis/Rendering/Modules/Atmosphere/SkySettings.h"

using namespace Ignis;

namespace
{

GPULightData extracted_sun(Math::Vec3f toward, SkyType sky_type)
{
    Scene scene;
    scene.create_entity("sky").add_component<SkyComponent>().type = sky_type;
    Entity sun                                                    = scene.create_entity("sun");
    sun.add_component<DirectionalLightComponent>().intensity      = Photometry::legacy_lux(2.0f);
    IgnisTests::aim(sun, toward * -1.0f);

    SceneExtractor extractor;
    extractor.prepare(scene);
    return extractor.extract(scene, IgnisTests::look_from({0.0f, 1.0f, -3.0f})).lights.front();
}

// A view that has rendered an atmosphere scene once, so its tables are filled.
struct Tables
{
    SceneView view;

    explicit Tables(Math::Vec3f ground_albedo = {0.3f, 0.3f, 0.3f})
    {
        IgnisTests::init_renderer();
        Scene scene;
        scene.create_entity("sky").add_component<SkyComponent>().ground_albedo = ground_albedo;

        SceneExtractor extractor;
        SceneRenderer  renderer;
        extractor.prepare(scene);
        view.resize(16, 16);
        Renderer::begin_frame(nullptr);
        RGBuilder builder;
        renderer.render_post(
            view,
            renderer.render_scene(view, extractor.extract(scene, IgnisTests::look_from({0.0f, 1.0f, -3.0f})), builder),
            builder);
        builder.execute(RenderSystem::get_command_list());
        Renderer::end_frame();
    }
};

Math::Vec3f texel(GRITexture2D* table, uint32_t width, uint32_t x, uint32_t y)
{
    Vector<uint8_t> bytes;
    RenderSystem::get_gri()->read_texture_sync(table, 0, 0, bytes);
    const auto* values = reinterpret_cast<const __fp16*>(bytes.data()) + (y * width + x) * 4;
    return {values[0], values[1], values[2]};
}

// The sky towards one direction, with a sun towards another. A wide disc covers the middle of the image.
Math::Vec3f sky_towards(Math::Vec3f view, Math::Vec3f toward_sun, float intensity = 2.0f)
{
    Scene scene;
    scene.create_entity("sky").add_component<SkyComponent>().sun_disc_angle = 5.0f;
    Entity sun                                                              = scene.create_entity("sun");
    sun.add_component<DirectionalLightComponent>().intensity                = Photometry::legacy_lux(intensity);
    IgnisTests::aim(sun, Math::normalized(toward_sun) * -1.0f);
    const Math::Vec3f eye = {0.0f, 1.0f, 0.0f};
    return IgnisTests::render(scene, IgnisTests::look_from(eye, eye + Math::normalized(view))).at(0.0f, 0.0f);
}

constexpr uint32_t k_indirect_diffuse  = 9;
constexpr uint32_t k_indirect_specular = 10;

// A ball under an atmosphere, rendered frame after frame by one view as a viewport does.
struct Ball
{
    Scene          scene;
    Entity         sun;
    SceneExtractor extractor;
    SceneRenderer  renderer;
    SceneView      view;

    explicit Ball(Math::Vec3f toward_sun)
    {
        IgnisTests::init_renderer();
        scene.create_entity("sky").add_component<SkyComponent>();
        sun                                                      = scene.create_entity("sun");
        sun.add_component<DirectionalLightComponent>().intensity = Photometry::legacy_lux(4.0f);
        move_sun(toward_sun);
        IgnisTests::add_shape(scene, PrimitiveShape::Sphere);
        view.resize(64, 64);

        constexpr uint16_t k_table[2] = {0x3A66, 0x2E66};
        GRITexture2DDesc   lut;
        lut.width = lut.height = 1;
        lut.format             = GRIPixelFormat::RG16Float;
        lut.initial_data       = k_table;
        lut.initial_data_size  = sizeof(k_table);
        Renderer::get_global_cache().set_brdf_lut(
            create_shared<RenderTexture2D>(RenderSystem::get_gri()->create_texture2d(lut), 1u, 1u, lut.format));
    }
    ~Ball()
    {
        Renderer::get_global_cache().set_brdf_lut(nullptr);
    }

    void move_sun(Math::Vec3f toward)
    {
        IgnisTests::aim(sun, Math::normalized(toward) * -1.0f);
    }

    Math::Vec3f frame(uint32_t debug_mode = k_indirect_diffuse)
    {
        view.debug_mode = debug_mode;
        extractor.prepare(scene);
        Renderer::begin_frame(nullptr);
        RGBuilder builder;
        renderer.render_post(
            view,
            renderer.render_scene(view, extractor.extract(scene, IgnisTests::look_from({0.0f, 1.5f, -3.0f})), builder),
            builder);
        builder.execute(RenderSystem::get_command_list());
        Renderer::end_frame();

        IgnisTests::Image image;
        image.size = 64;
        RenderSystem::get_gri()->read_texture_sync(view.get_output(), 0, 0, image.bgra);
        return image.at(0.0f, 0.1f);
    }
};

// The sun the atmosphere took among two lights, told apart by which way they aim.
Math::Vec3f chosen_sun(float first_intensity, bool first_ticked, float second_intensity, bool second_ticked)
{
    Scene scene;
    scene.create_entity("sky").add_component<SkyComponent>();
    const auto add = [&](Math::Vec3f toward, float intensity, bool ticked)
    {
        Entity entity        = scene.create_entity("light");
        auto&  light         = entity.add_component<DirectionalLightComponent>();
        light.intensity      = Photometry::legacy_lux(intensity);
        light.atmosphere_sun = ticked;
        IgnisTests::aim(entity, toward * -1.0f);
    };
    add({1.0f, 0.0f, 0.0f}, first_intensity, first_ticked);
    add({0.0f, 1.0f, 0.0f}, second_intensity, second_ticked);

    SceneExtractor extractor;
    extractor.prepare(scene);
    const RenderScene& rs = extractor.extract(scene, IgnisTests::look_from({0.0f, 1.0f, -3.0f}));
    // The sun leads the directional lights, so it keeps the cascades.
    CHECK((rs.lights.front().direction + rs.settings.get<SkySettings>().atmosphere->sun_direction).length() < 0.001f);
    return rs.settings.get<SkySettings>().atmosphere->sun_direction;
}

} // namespace

TEST_SUITE("Atmosphere")
{
    TEST_CASE("transmittance_is_the_optical_depth_of_the_air_above")
    {
        const AtmosphereParams air = make_atmosphere_params();
        // Straight up the integrals are the scale heights and the area of the ozone tent.
        const Math::Vec3f up = transmittance_to_space(air, 0.0f, 1.0f);
        CHECK(up.x == doctest::Approx(0.940f).epsilon(0.01));
        CHECK(up.y == doctest::Approx(0.868f).epsilon(0.01));
        CHECK(up.z == doctest::Approx(0.762f).epsilon(0.01));

        const Math::Vec3f level = transmittance_to_space(air, 0.0f, 0.0f);
        CHECK(level.x > 4.0f * level.z);
        CHECK(level.x < up.x);
        CHECK(transmittance_to_space(air, 0.0f, -0.01f) == Math::Vec3f::zero());
        CHECK(sun_tint(air, {1.0f, -0.05f, 0.0f}) == Math::Vec3f::zero());
    }

    TEST_CASE("the_air_colours_the_first_directional_light_only_under_an_atmosphere")
    {
        const Math::Vec3f low = Math::normalized(Math::Vec3f{1.0f, 0.03f, 0.0f});

        const GPULightData tinted = extracted_sun(low, SkyType::Atmosphere);
        CHECK(tinted.color.x > 3.0f * tinted.color.z);
        CHECK(tinted.shadow_index == 0);

        CHECK(extracted_sun(low, SkyType::HDRI).color == Math::Vec3f::one());

        const GPULightData set = extracted_sun(Math::normalized(Math::Vec3f{1.0f, -0.2f, 0.0f}), SkyType::Atmosphere);
        CHECK(set.color == Math::Vec3f::zero());
        CHECK(set.shadow_index == -1);
    }

    TEST_CASE("the_transmittance_table_matches_the_cpu")
    {
        Tables                 tables;
        const AtmosphereParams air = make_atmosphere_params();
        REQUIRE(IgnisTests::atmosphere_of(tables.view).transmittance);

        // The first texel is straight up from the ground, the last of its row is along the horizon.
        GRITexture2D* table = IgnisTests::atmosphere_of(tables.view).transmittance.get();
        for (const auto& [x, mu] : {std::pair<uint32_t, float>{0u, 1.0f}, {255u, 0.0f}})
        {
            const Math::Vec3f gpu = texel(table, 256, x, 0);
            const Math::Vec3f cpu = transmittance_to_space(air, 0.0f, mu);
            CHECK(gpu.x == doctest::Approx(cpu.x).epsilon(0.02));
            CHECK(gpu.y == doctest::Approx(cpu.y).epsilon(0.02));
            CHECK(gpu.z == doctest::Approx(cpu.z).epsilon(0.02));
        }
    }

    TEST_CASE("multiscattering_is_bounded_and_takes_the_ground_bounce")
    {
        Tables dark({0.0f, 0.0f, 0.0f});
        Tables bright({1.0f, 1.0f, 1.0f});
        // Sun overhead, at the ground.
        const Math::Vec3f low  = texel(IgnisTests::atmosphere_of(dark.view).multiscatter.get(), 32, 31, 0);
        const Math::Vec3f high = texel(IgnisTests::atmosphere_of(bright.view).multiscatter.get(), 32, 31, 0);
        CHECK(low.z > 0.0f);
        CHECK(high.z > low.z);
        CHECK(high.z < 1.0f);
        CHECK(low.z > low.x); // the sky's second bounce is blue
    }

    TEST_CASE("the_sky_is_blue_overhead_and_red_around_a_low_sun")
    {
        const Math::Vec3f overhead = sky_towards({0.0f, 1.0f, 0.1f}, {1.0f, 1.0f, 0.0f});
        CHECK(overhead.z > overhead.x + 30.0f);

        const Math::Vec3f low      = {1.0f, 0.05f, 0.0f};
        const Math::Vec3f near_sun = sky_towards({1.0f, 0.2f, 0.0f}, low);
        const Math::Vec3f opposite = sky_towards({-1.0f, 0.2f, 0.0f}, low);
        CHECK(near_sun.x > near_sun.z);
        CHECK(near_sun.x - near_sun.z > opposite.x - opposite.z + 30.0f);
    }

    TEST_CASE("the_suns_disc_is_where_the_light_comes_from")
    {
        for (const Math::Vec3f toward :
             {Math::Vec3f{1.0f, 1.0f, 0.0f}, Math::Vec3f{-1.0f, 1.0f, 0.0f}, Math::Vec3f{0.0f, 1.0f, 1.0f}})
        {
            CHECK(sky_towards(toward, toward).x > 240.0f);
            CHECK(sky_towards({-toward.x, toward.y, -toward.z}, toward).x < 200.0f);
        }
        CHECK(sky_towards({0.0f, 1.0f, 1.0f}, {0.0f, 1.0f, 1.0f}, 0.0f) == Math::Vec3f::zero());
    }

    TEST_CASE("the_sky_lights_what_stands_under_it")
    {
        Ball ball({0.0f, 1.0f, -1.0f});
        for (const uint32_t mode : {k_indirect_diffuse, k_indirect_specular})
        {
            const Math::Vec3f lit = ball.frame(mode);
            CHECK(lit.z > 20.0f);
            CHECK(lit.z > lit.x);
        }
    }

    TEST_CASE("the_sky_light_follows_the_sun_over_a_few_frames")
    {
        const Math::Vec3f noon = {0.0f, 1.0f, -0.2f};
        const Math::Vec3f dusk = {1.0f, 0.1f, 0.0f};
        const Math::Vec3f want = Ball(dusk).frame();

        Ball              ball(noon);
        const Math::Vec3f before = ball.frame();
        REQUIRE(before != want);

        const GRITexture2D* first = IgnisTests::atmosphere_of(ball.view).environment().irradiance->get_texture();
        ball.frame();
        CHECK(IgnisTests::atmosphere_of(ball.view).environment().irradiance->get_texture() == first);
        CHECK(IgnisTests::atmosphere_of(ball.view).stage == 0);

        ball.move_sun(dusk);
        CHECK(ball.frame() == before);
        for (uint32_t i = 1; i < k_sky_light_stages; ++i)
        {
            ball.frame();
        }
        CHECK(ball.frame() == want);
        CHECK(IgnisTests::atmosphere_of(ball.view).stage == 0);
    }

    TEST_CASE("the_sun_is_the_ticked_light_and_otherwise_the_brightest")
    {
        const auto is_first = [](Math::Vec3f sun) { return sun.x > 0.9f; };
        CHECK(is_first(chosen_sun(1.0f, true, 5.0f, false)));
        CHECK_FALSE(is_first(chosen_sun(5.0f, false, 1.0f, true)));
        CHECK(is_first(chosen_sun(5.0f, false, 1.0f, false)));
        CHECK_FALSE(is_first(chosen_sun(1.0f, false, 5.0f, false)));
        CHECK(is_first(chosen_sun(5.0f, true, 1.0f, true)));
    }
}
