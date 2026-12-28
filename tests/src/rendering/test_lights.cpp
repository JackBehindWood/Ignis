#include "igpch.h"
#include "doctest/doctest.h"
#include "../support/probe.h"
#include "../support/scene.h"

using namespace Ignis;

namespace
{

float falloff_at(const char* distance)
{
    constexpr const char* k_hlsl = R"(
#include "Lights.hlsl"
float4 PSMain(ProbeIn input) : SV_TARGET { return float4(distance_attenuation(DISTANCE, 100.0) * 0.5, 0.0, 0.0, 1.0); }
)";
    return IgnisTests::probe_pixel(k_hlsl, {{"DISTANCE", distance}})[0];
}

// A plane facing -Z, seen from z = -5. The half width of the view at the plane is 2.07.
constexpr float k_half_width = 2.071f;

Entity add_wall(Scene& scene)
{
    Entity wall = IgnisTests::add_shape(scene, PrimitiveShape::Plane, {}, {6.0f, 6.0f, 1.0f});
    wall.get_component<MaterialComponent>().roughness_factor = 1.0f;
    return wall;
}

IgnisTests::Image view(Scene& scene, uint32_t debug_mode = 0)
{
    return IgnisTests::render(scene, IgnisTests::look_from({0.0f, 0.0f, -5.0f}), 64, debug_mode);
}

} // namespace

TEST_SUITE("Lights")
{
    TEST_CASE("point_and_spot_falloff_is_inverse_square")
    {
        CHECK(falloff_at("1.0") == doctest::Approx(0.5f).epsilon(0.02));
        CHECK(falloff_at("2.0") == doctest::Approx(0.125f).epsilon(0.05));
        CHECK(falloff_at("101.0") == 0.0f);
    }

    TEST_CASE("a_spot_light_lights_inside_its_cone_only")
    {
        Scene scene;
        add_wall(scene);
        Entity light                                       = scene.create_entity("spot");
        light.add_component<TransformComponent>().position = {0.0f, 0.0f, -3.0f};
        auto& spot                                         = light.add_component<SpotLightComponent>();
        IgnisTests::aim(light, {0.0f, 0.0f, 1.0f});
        spot.inner_cone_angle = 10.0f;
        spot.outer_cone_angle = 20.0f;
        spot.intensity        = Photometry::legacy_spot_lumens(20.0f);

        const auto  image    = view(scene);
        const float centre   = image.at(0.0f, 0.0f).x;
        const float penumbra = image.at(0.8f / k_half_width, 0.0f).x; // 15 degrees off the axis
        const float outside  = image.at(1.6f / k_half_width, 0.0f).x; // 28 degrees
        CHECK(centre > 100.0f);
        CHECK(penumbra > 10.0f);
        CHECK(penumbra < centre - 30.0f);
        CHECK(outside == 0.0f);
    }

    TEST_CASE("the_lighting_only_view_takes_the_colour_out_of_surfaces")
    {
        Scene  scene;
        Entity wall                                           = add_wall(scene);
        wall.get_component<MaterialComponent>().albedo_colour = {1.0f, 0.0f, 0.0f, 1.0f};
        Entity light                                          = scene.create_entity("point");
        light.add_component<TransformComponent>().position    = {0.0f, 0.0f, -3.0f};
        light.add_component<PointLightComponent>().intensity  = Photometry::legacy_point_lumens(20.0f);

        const auto lit  = view(scene).at(0.0f, 0.0f);
        const auto only = view(scene, 12).at(0.0f, 0.0f);
        CHECK(lit.x > lit.y + 50.0f);
        CHECK(only.x > 50.0f);
        CHECK(only.x == doctest::Approx(only.y).epsilon(0.02));
        CHECK(only.x == doctest::Approx(only.z).epsilon(0.02));
    }

    TEST_CASE("the_light_count_view_gets_hotter_with_each_light_in_reach")
    {
        Scene scene;
        add_wall(scene);
        const auto add_light = [&](float x, float radius)
        {
            Entity light                                       = scene.create_entity("point");
            light.add_component<TransformComponent>().position = {x, 0.0f, -1.0f};
            auto& point                                        = light.add_component<PointLightComponent>();
            point.radius                                       = radius;
            point.intensity                                    = 0.0f; // the count is of reach, not of light
        };
        const auto centre = [&] { return view(scene, 13).at(0.0f, 0.0f); };

        const auto none = centre();
        add_light(0.0f, 3.0f);
        const auto one = centre();
        add_light(0.5f, 3.0f);
        const auto two = centre();
        add_light(0.0f, 0.5f); // too far from the wall to reach it
        const auto unreached = centre();

        CHECK(none.x + none.y + none.z < one.x + one.y + one.z);
        CHECK(two.x > one.x);
        CHECK(unreached.x == two.x);
        CHECK(unreached.y == two.y);
    }

    TEST_CASE("a_hundred_point_lights_add_up_to_one_a_hundred_times_as_bright")
    {
        const auto lit = [](int count, float intensity)
        {
            Scene scene;
            add_wall(scene);
            for (int i = 0; i < count; ++i)
            {
                Entity light                                         = scene.create_entity("point");
                light.add_component<TransformComponent>().position   = {0.0f, 0.0f, -2.0f};
                light.add_component<PointLightComponent>().intensity = Photometry::legacy_point_lumens(intensity);
            }
            return view(scene).at(0.0f, 0.0f).x;
        };
        const float one = lit(1, 10.0f);
        CHECK(one > 50.0f);
        CHECK(lit(100, 0.1f) == doctest::Approx(one).epsilon(0.02));
    }

    TEST_CASE("lights_outside_the_view_are_not_extracted")
    {
        Scene      scene;
        const auto add = [&](Math::Vec3f position, float radius)
        {
            Entity light                                       = scene.create_entity("point");
            light.add_component<TransformComponent>().position = position;
            light.add_component<PointLightComponent>().radius  = radius;
        };
        add({0.0f, 0.0f, 0.0f}, 1.0f);
        add({0.0f, 0.0f, -20.0f}, 1.0f); // behind the camera
        add({50.0f, 0.0f, 0.0f}, 1.0f);
        add({0.0f, 0.0f, -6.0f}, 3.0f); // behind it, but reaching into view

        SceneExtractor     extractor;
        const RenderScene& rs = extractor.extract(scene, IgnisTests::look_from({0.0f, 0.0f, -5.0f}));
        CHECK(rs.frame_data.num_punctual_lights == 2);
        CHECK(rs.lights.size() == 2);
    }

    TEST_CASE("punctual_lights_are_ordered_by_importance")
    {
        Scene      scene;
        const auto add_point = [&](float z, float intensity)
        {
            Entity light                                       = scene.create_entity("point");
            light.add_component<TransformComponent>().position = {0.0f, 0.0f, z};
            auto& point                                        = light.add_component<PointLightComponent>();
            point.radius                                       = 2.0f;
            point.intensity                                    = Photometry::legacy_point_lumens(intensity);
        };
        add_point(0.0f, 1.0f);
        add_point(20.0f, 5.0f); // brighter, but small on screen
        Entity spot                                       = scene.create_entity("spot");
        spot.add_component<TransformComponent>().position = {0.0f, 0.0f, -4.0f};
        auto& cone                                        = spot.add_component<SpotLightComponent>();
        cone.radius                                       = 2.0f;
        cone.intensity                                    = Photometry::legacy_spot_lumens(3.0f);

        SceneExtractor     extractor;
        const RenderScene& rs = extractor.extract(scene, IgnisTests::look_from({0.0f, 0.0f, -5.0f}));
        REQUIRE(rs.lights.size() == 3);
        CHECK(rs.lights[0].type == LightType::Spot);
        CHECK(rs.lights[1].position.z == 0.0f);
        CHECK(rs.lights[2].position.z == 20.0f);
    }

    TEST_CASE("the_least_important_lights_are_dropped_past_the_limit")
    {
        IgnisTests::init_log(); // the extractor warns
        Scene scene;
        for (uint32_t i = 0; i < k_max_punctual_lights + 10; ++i)
        {
            Entity light = scene.create_entity("point");
            light.add_component<TransformComponent>();
            light.add_component<PointLightComponent>().intensity =
                Photometry::legacy_point_lumens(i < 10 ? 0.5f : 1.0f);
        }

        SceneExtractor     extractor;
        const RenderScene& rs = extractor.extract(scene, IgnisTests::look_from({0.0f, 0.0f, -5.0f}));
        REQUIRE(rs.lights.size() == k_max_punctual_lights);
        CHECK(rs.lights.back().intensity == doctest::Approx(Photometry::legacy_lux(1.0f)));
    }

    TEST_CASE("a_scene_without_lights_draws_black")
    {
        Scene scene;
        add_wall(scene);
        CHECK(view(scene).at(0.0f, 0.0f).x == 0.0f);
    }

    TEST_CASE("one_stop_of_exposure_doubles_the_light")
    {
        const auto shade = [](float intensity, float exposure)
        {
            Scene scene;
            add_wall(scene);
            Entity light = scene.create_entity("sun");
            auto&  sun   = light.add_component<DirectionalLightComponent>();
            IgnisTests::aim(light, {0.0f, 0.0f, 1.0f});
            sun.intensity = Photometry::legacy_lux(intensity);
            auto& post    = scene.create_entity("post").add_component<PostProcessComponent>();
            post.ev100    = Photometry::ev100_from_legacy_exposure(exposure);
            post.bloom    = false;
            return view(scene).at(0.0f, 0.0f).x;
        };
        CHECK(shade(1.0f, 1.0f) == doctest::Approx(shade(2.0f, 0.0f)).epsilon(0.01));
        CHECK(shade(1.0f, 1.0f) > shade(1.0f, 0.0f) + 20.0f);
    }

    TEST_CASE("the_occlusion_and_emissive_views_show_their_channel")
    {
        Scene  scene;
        Entity wall                = add_wall(scene);
        auto&  material            = wall.get_component<MaterialComponent>();
        material.emissive_colour   = {0.0f, 1.0f, 0.0f, 1.0f};
        const Math::Vec3f occluded = view(scene, 5).at(0.0f, 0.0f);
        CHECK(occluded.x == 255.0f); // no map: unoccluded
        CHECK(occluded.z == 255.0f);
        const Math::Vec3f emissive = view(scene, 6).at(0.0f, 0.0f);
        CHECK(emissive.x == 0.0f);
        CHECK(emissive.y == 255.0f);
    }
}

TEST_SUITE("LightingViews")
{
    TEST_CASE("a_metal_has_direct_specular_and_no_diffuse")
    {
        Scene  scene;
        Entity wall              = add_wall(scene);
        auto&  material          = wall.get_component<MaterialComponent>();
        material.metallic_factor = 1.0f;
        Entity light             = scene.create_entity("sun");
        auto&  sun               = light.add_component<DirectionalLightComponent>();
        IgnisTests::aim(light, {0.0f, 0.0f, 1.0f});

        CHECK(view(scene, 7).at(0.0f, 0.0f).x == 0.0f); // direct diffuse
        CHECK(view(scene, 8).at(0.0f, 0.0f).x > 20.0f); // direct specular
        CHECK(view(scene, 9).at(0.0f, 0.0f).x == 0.0f); // no sky: no indirect light
        CHECK(view(scene, 10).at(0.0f, 0.0f).x == 0.0f);
    }
}
