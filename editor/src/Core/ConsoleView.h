#pragma once

#include "Core/ConsoleSink.h"

namespace Ignis
{

inline constexpr size_t k_level_count = 6;
using LevelCounts                     = std::array<uint32_t, k_level_count>;

struct ConsoleFilter
{
    std::array<bool, k_level_count> levels{true, true, true, true, true, true};
    String                          search;
    bool                            collapse = false;
};

struct ConsoleRow
{
    size_t   index = 0; // into the entries
    uint32_t count = 1; // more than one when collapsed
};

const char* level_name(spdlog::level::level_enum level);

// What the console lists. User input passes every level filter.
Vector<ConsoleRow> build_rows(const Vector<LogEntry>& entries, const ConsoleFilter& filter);
LevelCounts        count_levels(const Vector<LogEntry>& entries);
String             copy_text(const Vector<LogEntry>& entries, const Vector<size_t>& indices);

// The file of an entry; compilers record it relative to `build_dir`. Empty when unknown.
Path source_path(const String& file, const Path& build_dir);

} // namespace Ignis
