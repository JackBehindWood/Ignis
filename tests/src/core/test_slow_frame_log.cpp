#include "igpch.h"
#include "doctest/doctest.h"
#include "Ignis/Core/SlowFrameLog.h"

#include <thread>

using namespace Ignis;

TEST_SUITE("SlowFrameLog")
{
    TEST_CASE("only_a_slow_frame_is_described_longest_part_first")
    {
        SlowFrameLog log;
        log.begin();
        log.mark("quick");
        CHECK(log.finish(1000.0f).empty());

        log.begin();
        std::this_thread::sleep_for(std::chrono::milliseconds(3));
        log.mark("short");
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
        log.mark("long");
        const String text = log.finish(10.0f);
        CHECK(text.find("long") != String::npos);
        CHECK(text.find("long") < text.find("short"));
    }
}
