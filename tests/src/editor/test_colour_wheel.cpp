#include "igpch.h"
#include "doctest/doctest.h"
#include "Editing/ColourWheel.h"

using namespace Ignis;

TEST_SUITE("ColourWheel")
{
    TEST_CASE("a_colour_survives_being_split_and_joined")
    {
        const Math::Vec3f rgb{1.1f, 0.9f, 1.3f};
        const Math::Vec3f back = ColourWheel::join(ColourWheel::split(rgb, 0.3f), 0.3f);
        CHECK(back.x == doctest::Approx(rgb.x));
        CHECK(back.y == doctest::Approx(rgb.y));
        CHECK(back.z == doctest::Approx(rgb.z));
    }

    TEST_CASE("the_puck_tints_without_changing_the_level")
    {
        const Math::Vec3f red = ColourWheel::join({1.0f, {1.0f, 0.0f}}, 0.3f);
        CHECK(red.x == doctest::Approx(1.3f));
        CHECK(red.y == doctest::Approx(0.85f));
        CHECK(red.z == doctest::Approx(0.85f));
        const Math::Vec3f other = ColourWheel::join({1.0f, {-0.3f, 0.8f}}, 0.3f);
        CHECK((other.x + other.y + other.z) / 3.0f == doctest::Approx(1.0f));
    }
}
