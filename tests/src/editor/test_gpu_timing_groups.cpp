#include "igpch.h"
#include "doctest/doctest.h"
#include "Editing/GpuTimingGroups.h"

using namespace Ignis;

TEST_SUITE("GpuTimingGroups")
{
    TEST_CASE("passes_are_grouped_by_stage")
    {
        CHECK(timing_group_of("GBuffer") == TimingGroup::Geometry);
        CHECK(timing_group_of("ShadowCascades") == TimingGroup::Lighting);
        CHECK(timing_group_of("SkyLightPrefilter") == TimingGroup::Lighting);
        CHECK(timing_group_of("Temporal") == TimingGroup::AntiAliasing);
        CHECK(timing_group_of("BloomUp") == TimingGroup::Post);
        CHECK(timing_group_of("OutlineComposite") == TimingGroup::Editor);
        CHECK(timing_group_of("SomethingNew") == TimingGroup::Other);
    }

    TEST_CASE("the_history_covers_two_seconds")
    {
        TimingHistory history;
        for (int i = 0; i < 40; ++i)
        {
            history.push(0.25f, static_cast<float>(i));
        }
        CHECK(history.values().size() == 8);
        CHECK(history.values().front() == 32.0f);
        CHECK(history.peak() == 39.0f);
        CHECK(history.average() == doctest::Approx(35.5f));
    }
}
