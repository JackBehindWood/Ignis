#pragma once

#include <Ignis/Foundation/Foundation.h>
#include <Ignis/Core/Log.h>

#pragma warning(push, 0)
#include <spdlog/sinks/base_sink.h>
#pragma warning(pop)

namespace Ignis
{

// What the user typed into the console, outside spdlog's own levels.
inline constexpr spdlog::level::level_enum k_user_level = static_cast<spdlog::level::level_enum>(10);

struct LogEntry
{
    spdlog::level::level_enum level = spdlog::level::info;
    String                    timestamp;
    String                    message;
    uint64_t                  id = 0;
    // Where it was logged; empty for user input and direct logger calls.
    String file;
    int    line = 0;
};

// Any thread may log, so readers take a copy.
class ConsoleSink : public spdlog::sinks::base_sink<Mutex>
{
public:
    static constexpr uint32_t k_capacity = 512;

    static ConsoleSink& get();

    // Changes whenever the entries do.
    uint64_t         revision();
    Vector<LogEntry> snapshot();
    void             clear();

    void push_user_input(const String& message);

protected:
    void sink_it_(const spdlog::details::log_msg& msg) override;
    void flush_() override
    {
    }

private:
    void push(spdlog::level::level_enum level, std::chrono::system_clock::time_point time, String message,
              const spdlog::source_loc& source = {});

    Deque<LogEntry> m_entries;
    uint64_t        m_revision = 0;
};

} // namespace Ignis
