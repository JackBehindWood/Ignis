#include "igpch.h"
#include "doctest/doctest.h"
#include "../support/scene.h"

using namespace Ignis;

namespace
{

// A floor and some blocks, under a few hundred small point and spot lights, some with shadows.
void build_crowd(Scene& scene)
{
    IgnisTests::add_shape(scene, PrimitiveShape::Cube, {0.0f, -0.1f, 0.0f}, {16.0f, 0.2f, 16.0f});
    for (int i = 0; i < 5; ++i)
    {
        IgnisTests::add_shape(scene, PrimitiveShape::Cube, {-4.0f + 2.0f * i, 0.5f, (i % 2) * 1.5f},
                              {0.6f, 1.0f, 0.6f});
    }

    uint32_t   state  = 12345;
    const auto random = [&](float low, float high)
    {
        state = state * 1664525u + 1013904223u;
        return low + (high - low) * static_cast<float>(state >> 8) / static_cast<float>(1u << 24);
    };
    for (int i = 0; i < 300; ++i)
    {
        Entity entity      = scene.create_entity("light");
        auto&  transform   = entity.add_component<TransformComponent>();
        transform.position = {random(-7.0f, 7.0f), random(0.2f, 2.5f), random(-7.0f, 7.0f)};
        const Math::Vec3f color{random(0.1f, 1.0f), random(0.1f, 1.0f), random(0.1f, 1.0f)};
        if (i % 3 == 0)
        {
            auto& spot = entity.add_component<SpotLightComponent>();
            IgnisTests::aim(entity, {random(-1.0f, 1.0f), -1.0f, random(-1.0f, 1.0f)});
            spot.color            = color;
            spot.radius           = random(0.5f, 5.0f);
            spot.intensity        = Photometry::legacy_spot_lumens(2.0f);
            spot.inner_cone_angle = 5.0f;
            spot.outer_cone_angle = random(10.0f, 90.0f);
            spot.cast_shadows     = i % 30 == 0;
        }
        else if (i % 5 == 2)
        {
            auto& rect      = entity.add_component<RectLightComponent>();
            transform.scale = {random(0.1f, 2.0f), 1.0f, random(0.1f, 2.0f)};
            IgnisTests::aim(entity, {random(-1.0f, 1.0f), random(-1.0f, 0.5f), random(-1.0f, 1.0f)});
            rect.color     = color;
            rect.radius    = random(0.5f, 4.0f);
            rect.intensity = Photometry::legacy_rect_lumens(0.6f);
        }
        else
        {
            auto& point        = entity.add_component<PointLightComponent>();
            point.color        = color;
            point.radius       = random(0.3f, 3.0f);
            point.intensity    = Photometry::legacy_point_lumens(0.4f);
            point.cast_shadows = i % 50 == 1;
        }
    }
}

// How many channel values differ between clustered and unclustered shading of the same frame.
uint32_t differences(Scene& scene, const CameraData& camera, uint32_t samples)
{
    Renderer::set_msaa_samples(samples);
    const IgnisTests::Image clustered = IgnisTests::render(scene, camera, 256);
    const IgnisTests::Image reference = IgnisTests::render(scene, camera, 256, 0, false);
    Renderer::set_msaa_samples(RendererConfig{}.msaa_samples);

    uint32_t differing = 0, lit = 0;
    for (size_t i = 0; i < reference.bgra.size(); ++i)
    {
        differing += clustered.bgra[i] != reference.bgra[i];
        lit += i % 4 != 3 && reference.bgra[i] > 8;
    }
    CHECK(lit > reference.bgra.size() / 20);
    return differing;
}

} // namespace

TEST_SUITE("LightClusters")
{
    TEST_CASE("clustered_shading_gives_the_image_of_unclustered_shading")
    {
        IgnisTests::init_renderer();
        Scene scene;
        build_crowd(scene);

        const CameraData outside = IgnisTests::look_from({2.0f, 5.0f, -11.0f});
        const CameraData among   = IgnisTests::look_from({0.3f, 0.9f, -1.0f}, {1.0f, 0.5f, 6.0f});
        // Near and far swapped, so that it matches the reversed depth test.
        const Math::Vec3f eye{3.0f, 7.0f, -7.0f};
        const CameraData  flat =
            CameraData::from_matrices(Math::look_at(eye, Math::Vec3f{}, Math::Vec3f{0.0f, 1.0f, 0.0f}),
                                      Math::ortho(-6.0f, 6.0f, -6.0f, 6.0f, 40.0f, 0.1f), eye);

        for (const uint32_t samples : {1u, 4u})
        {
            CAPTURE(samples);
            CHECK(differences(scene, outside, samples) == 0);
            CHECK(differences(scene, among, samples) == 0);
            CHECK(differences(scene, flat, samples) == 0);
        }
    }

    TEST_CASE("the_cluster_view_tells_empty_full_and_overflowed_apart")
    {
        Scene scene;
        IgnisTests::add_shape(scene, PrimitiveShape::Plane, {}, {6.0f, 6.0f, 1.0f});
        const auto add_lights = [&](int count)
        {
            for (int i = 0; i < count; ++i)
            {
                Entity light                                         = scene.create_entity("point");
                light.add_component<TransformComponent>().position   = {0.0f, 0.0f, -1.0f};
                light.add_component<PointLightComponent>().intensity = Photometry::legacy_point_lumens(0.01f);
            }
        };
        const CameraData camera = IgnisTests::look_from({0.0f, 0.0f, -5.0f});
        const auto       centre = [&] { return IgnisTests::render(scene, camera, 64, 14).at(0.0f, 0.0f); };

        const auto empty = centre();
        add_lights(2);
        const auto few = centre();
        add_lights(298);
        const auto overflowed = centre();

        CHECK(empty.x + empty.y + empty.z < 80.0f);
        CHECK(few.z > 150.0f);
        CHECK(few.x < 50.0f);
        CHECK(overflowed.x > 150.0f);
        CHECK(overflowed.z > 150.0f);
        CHECK(overflowed.y < 50.0f);
    }

    TEST_CASE("more_lights_than_a_cluster_holds_still_draw")
    {
        Scene  scene;
        Entity wall = IgnisTests::add_shape(scene, PrimitiveShape::Plane, {}, {6.0f, 6.0f, 1.0f});
        for (int i = 0; i < 300; ++i)
        {
            Entity light                                         = scene.create_entity("point");
            light.add_component<TransformComponent>().position   = {0.0f, 0.0f, -1.0f};
            light.add_component<PointLightComponent>().intensity = Photometry::legacy_point_lumens(0.01f);
        }
        const CameraData camera = IgnisTests::look_from({0.0f, 0.0f, -5.0f});
        CHECK(IgnisTests::render(scene, camera).at(0.0f, 0.0f).x > 20.0f);
    }
}
