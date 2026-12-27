#include "igpch.h"
#include "doctest/doctest.h"
#include "Ignis/UI/RenderExtent.h"

using namespace Ignis;

TEST_SUITE("RenderExtent")
{
    TEST_CASE("panel_points_become_display_pixels")
    {
        CHECK(to_pixel_extent(765.0f, 519.0f, 2.0f, 2.0f) == RenderExtent{1530, 1038});
        CHECK(to_pixel_extent(765.5f, 519.0f, 1.0f, 1.0f) == RenderExtent{765, 519});
        CHECK(to_pixel_extent(100.0f, 50.0f, 1.5f, 1.5f) == RenderExtent{150, 75});
        CHECK(to_pixel_extent(-4.0f, 0.0f, 2.0f, 2.0f) == RenderExtent{0, 0});
    }
}
