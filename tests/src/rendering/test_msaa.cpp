#include "igpch.h"
#include "doctest/doctest.h"
#include "../support/scene.h"

using namespace Ignis;

TEST_SUITE("Msaa")
{
    TEST_CASE("a_geometry_edge_blends_with_the_background")
    {
        Scene  scene;
        Entity quad                                             = IgnisTests::add_shape(scene, PrimitiveShape::Plane);
        quad.get_component<MaterialComponent>().emissive_colour = {1.0f, 1.0f, 1.0f, 1.0f};
        const auto image = IgnisTests::render(scene, IgnisTests::look_from({0.0f, 0.0f, -5.0f}));

        const float inside  = image.at(0.0f, 0.0f).x;
        int         blended = 0;
        for (int i = 0; i < 64; ++i)
        {
            const float value = image.at(i / 31.5f - 1.0f, 0.0f).x;
            blended += value > 20.0f && value < inside - 10.0f;
        }
        CHECK(inside > 200.0f);
        CHECK(blended >= 1);
    }

    TEST_CASE("the_sample_count_can_be_changed_after_startup")
    {
        const auto blended_pixels = [](uint32_t samples)
        {
            IgnisTests::init_renderer();
            Renderer::set_msaa_samples(samples);
            Scene  scene;
            Entity quad = IgnisTests::add_shape(scene, PrimitiveShape::Plane);
            quad.get_component<MaterialComponent>().emissive_colour = {1.0f, 1.0f, 1.0f, 1.0f};
            const auto  image   = IgnisTests::render(scene, IgnisTests::look_from({0.0f, 0.0f, -5.0f}));
            const float inside  = image.at(0.0f, 0.0f).x;
            int         blended = 0;
            for (int i = 0; i < 64; ++i)
            {
                const float value = image.at(i / 31.5f - 1.0f, 0.0f).x;
                blended += value > 20.0f && value < inside - 10.0f;
            }
            CHECK(inside > 200.0f);
            return blended;
        };
        CHECK(blended_pixels(1) == 0);
        CHECK(blended_pixels(4) >= 1);
    }
}
