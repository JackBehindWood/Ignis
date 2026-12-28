#include <doctest/doctest.h>

#include <Ignis.h>

#include "Core/ConsoleSink.h"
#include "Core/ConsoleView.h"
#include "../support/gpu.h"
#include <thread>

using namespace Ignis;

namespace
{
LogEntry entry(spdlog::level::level_enum level, const char* message)
{
    LogEntry out;
    out.level     = level;
    out.timestamp = "10:00:00";
    out.message   = message;
    return out;
}
} // namespace

TEST_CASE("console: a snapshot is safe while another thread logs")
{
    auto           sink = std::make_shared<ConsoleSink>();
    spdlog::logger logger("t", sink);
    std::thread    writer(
        [&]
        {
            for (int i = 0; i < 2000; ++i)
            {
                logger.info("line {}", i);
            }
        });
    while (sink->revision() < 2000)
    {
        for (const LogEntry& e : sink->snapshot())
        {
            REQUIRE_FALSE(e.message.empty());
        }
    }
    writer.join();

    const auto entries = sink->snapshot();
    REQUIRE(entries.size() == ConsoleSink::k_capacity);
    CHECK(entries.back().message == "line 1999");
    CHECK(entries.back().id > entries.front().id);

    const uint64_t before = sink->revision();
    sink->clear();
    CHECK(sink->snapshot().empty());
    CHECK(sink->revision() != before);
}

TEST_CASE("console: filter, search, collapse, counts and copy")
{
    const Vector<LogEntry> entries = {entry(spdlog::level::info, "Loaded mesh"), entry(spdlog::level::warn, "Slow"),
                                      entry(spdlog::level::info, "Loaded mesh"), entry(k_user_level, "hello"),
                                      entry(spdlog::level::err, "Failed")};

    ConsoleFilter filter;
    CHECK(build_rows(entries, filter).size() == 5);

    filter.levels[spdlog::level::info] = false;
    CHECK(build_rows(entries, filter).size() == 3);

    filter        = {};
    filter.search = "MESH";
    CHECK(build_rows(entries, filter).size() == 2);

    filter.collapse = true;
    const auto rows = build_rows(entries, filter);
    REQUIRE(rows.size() == 1);
    CHECK(rows[0].index == 0);
    CHECK(rows[0].count == 2);

    const LevelCounts counts = count_levels(entries);
    CHECK(counts[spdlog::level::info] == 2);
    CHECK(counts[spdlog::level::err] == 1);

    CHECK(copy_text(entries, {1, 4}) == "10:00:00 [WARN] Slow\n10:00:00 [ERROR] Failed");
}

TEST_CASE("console: an entry from the log macros knows its file and line")
{
    IgnisTests::init_log();
    auto sink = std::make_shared<ConsoleSink>();
    Log::add_sink(sink);
    IG_CORE_WARN("located");
    const int line = __LINE__ - 1;

    const auto entries = sink->snapshot();
    REQUIRE_FALSE(entries.empty());
    CHECK(entries.back().file.ends_with("test_console.cpp"));
    CHECK(entries.back().line == line);

    CHECK(source_path("../a/b.cpp", "/repo/build") == Path("/repo/a/b.cpp"));
    CHECK(source_path("/abs/b.cpp", "/repo/build") == Path("/abs/b.cpp"));
    CHECK(source_path("", "/repo/build").empty());
}
