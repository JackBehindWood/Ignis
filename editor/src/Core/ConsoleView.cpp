#include "edpch.h"
#include "Core/ConsoleView.h"
#include "Utils/UIUtils.h"

namespace Ignis
{

const char* level_name(spdlog::level::level_enum level)
{
    if (level == k_user_level)
    {
        return "USER";
    }
    static constexpr const char* k_names[k_level_count] = {"TRACE", "DEBUG", "INFO", "WARN", "ERROR", "CRIT"};
    return static_cast<size_t>(level) < k_level_count ? k_names[level] : "?";
}

Vector<ConsoleRow> build_rows(const Vector<LogEntry>& entries, const ConsoleFilter& filter)
{
    Vector<ConsoleRow>           rows;
    UnorderedMap<String, size_t> seen;
    for (size_t i = 0; i < entries.size(); ++i)
    {
        const LogEntry& entry = entries[i];
        const auto      level = static_cast<size_t>(entry.level);
        if (level < k_level_count && !filter.levels[level])
        {
            continue;
        }
        if (!str_icontains(entry.message.c_str(), filter.search.c_str()))
        {
            continue;
        }
        if (filter.collapse)
        {
            const auto [it, added] = seen.try_emplace(std::to_string(level) + ':' + entry.message, rows.size());
            if (!added)
            {
                ++rows[it->second].count;
                continue;
            }
        }
        rows.push_back({i, 1});
    }
    return rows;
}

LevelCounts count_levels(const Vector<LogEntry>& entries)
{
    LevelCounts counts{};
    for (const LogEntry& entry : entries)
    {
        if (const auto level = static_cast<size_t>(entry.level); level < k_level_count)
        {
            ++counts[level];
        }
    }
    return counts;
}

String copy_text(const Vector<LogEntry>& entries, const Vector<size_t>& indices)
{
    String text;
    for (const size_t index : indices)
    {
        const LogEntry& entry = entries[index];
        if (!text.empty())
        {
            text += '\n';
        }
        text += entry.timestamp + " [" + level_name(entry.level) + "] " + entry.message;
    }
    return text;
}

Path source_path(const String& file, const Path& build_dir)
{
    if (file.empty())
    {
        return {};
    }
    const Path path = file;
    return (path.is_absolute() ? path : build_dir / path).lexically_normal();
}

} // namespace Ignis
