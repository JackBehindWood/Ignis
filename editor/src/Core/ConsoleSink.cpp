#include "edpch.h"
#include "Core/ConsoleSink.h"

#include <memory>

namespace Ignis
{

static std::shared_ptr<ConsoleSink> s_sink = std::make_shared<ConsoleSink>();

namespace
{
struct AutoRegister
{
    AutoRegister()
    {
        s_sink->set_level(spdlog::level::trace);
        Log::add_pending_sink(s_sink);
    }
} s_auto_register;
} // namespace

ConsoleSink& ConsoleSink::get()
{
    return *s_sink;
}

uint64_t ConsoleSink::revision()
{
    LockGuard<Mutex> lock(mutex_);
    return m_revision;
}

Vector<LogEntry> ConsoleSink::snapshot()
{
    LockGuard<Mutex> lock(mutex_);
    return {m_entries.begin(), m_entries.end()};
}

void ConsoleSink::clear()
{
    LockGuard<Mutex> lock(mutex_);
    m_entries.clear();
    ++m_revision;
}

void ConsoleSink::push_user_input(const String& message)
{
    LockGuard<Mutex> lock(mutex_);
    push(k_user_level, std::chrono::system_clock::now(), message);
}

void ConsoleSink::sink_it_(const spdlog::details::log_msg& msg)
{
    push(msg.level, msg.time, String(msg.payload.data(), msg.payload.size()), msg.source);
}

void ConsoleSink::push(spdlog::level::level_enum level, std::chrono::system_clock::time_point time, String message,
                       const spdlog::source_loc& source)
{
    const auto tt = std::chrono::system_clock::to_time_t(time);
    std::tm    tm_buf{};
    localtime_r(&tt, &tm_buf);
    char ts[9];
    std::strftime(ts, sizeof(ts), "%H:%M:%S", &tm_buf);

    m_entries.push_back(
        {level, ts, std::move(message), ++m_revision, source.filename ? source.filename : "", source.line});
    if (m_entries.size() > k_capacity)
    {
        m_entries.pop_front();
    }
}

} // namespace Ignis
