#include "igpch.h"
#include "doctest/doctest.h"
#include "../support/scene.h"

using namespace Ignis;

TEST_SUITE("Timings")
{
    TEST_CASE("a_finished_frame_reports_the_time_of_each_pass")
    {
        Scene scene;
        IgnisTests::add_shape(scene, PrimitiveShape::Cube);
        IgnisTests::render(scene, IgnisTests::look_from({0.0f, 0.0f, -4.0f}));
        RenderSystem::get_gri()->wait_for_frames(0);

        const Vector<GRIPassTiming>& timings = RenderSystem::get_gri()->get_pass_timings();
        const auto                   has     = [&](StringView name)
        {
            return std::any_of(timings.begin(), timings.end(), [&](const GRIPassTiming& t)
                               { return t.name.find(name) != String::npos && t.milliseconds >= 0.0f; });
        };
        CHECK(has("DepthPrePass"));
        CHECK(has("ForwardScene"));
        CHECK(has("Develop"));
    }
}
