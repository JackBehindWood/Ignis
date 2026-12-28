#include "igpch.h"
#include "doctest/doctest.h"
#include "../support/scene.h"

using namespace Ignis;

TEST_SUITE("Depth")
{
    TEST_CASE("distant_surfaces_a_millimetre_apart_do_not_fight")
    {
        // Drawn in either order, so the result cannot come from which surface happens to be drawn last.
        for (const bool front_first : {true, false})
        {
            CAPTURE(front_first);
            Scene scene;
            for (const bool front : {front_first, !front_first})
            {
                Entity wall = IgnisTests::add_shape(scene, PrimitiveShape::Plane, {0.0f, 0.0f, front ? 0.0f : 0.001f},
                                                    {100.0f, 100.0f, 1.0f});
                wall.get_component<MaterialComponent>().albedo_colour =
                    front ? Math::LinearColour{1.0f, 0.0f, 0.0f, 1.0f} : Math::LinearColour{0.0f, 1.0f, 0.0f, 1.0f};
            }

            const IgnisTests::Image image =
                IgnisTests::render(scene, IgnisTests::look_from({0.0f, 0.0f, -90.0f}), 64, 1);

            const Math::Vec3f centre = image.at(0.0f, 0.0f);
            CHECK(centre.x > 200.0f);
            CHECK(centre.y < 50.0f);
        }
    }
}
