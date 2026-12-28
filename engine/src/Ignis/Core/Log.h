#pragma once

#include "Ignis/Core/Base.h"
#include <memory>

// This ignores all warnings raised inside External headers
#pragma warning(push, 0)
#include <spdlog/spdlog.h>
#include <spdlog/fmt/ostr.h>
#pragma warning(pop)

namespace Ignis
{

class Log
{
public:
    static void init(bool log_to_file = true);
    static void add_sink(spdlog::sink_ptr sink);
    static void add_pending_sink(spdlog::sink_ptr sink);

    static std::shared_ptr<spdlog::logger>& get_core_logger()
    {
        return s_core_logger;
    }
    static std::shared_ptr<spdlog::logger>& get_client_logger()
    {
        return s_client_logger;
    }

private:
    static std::shared_ptr<spdlog::logger> s_core_logger;
    static std::shared_ptr<spdlog::logger> s_client_logger;
};

} // namespace Ignis

// SPDLOG_LOGGER_CALL records the file and line, which the editor's console links to.
#define IG_LOG_(logger, severity, ...)                                                                                 \
    SPDLOG_LOGGER_CALL(::Ignis::Log::get_##logger##_logger(), spdlog::level::severity, __VA_ARGS__)

// Core log macros
#define IG_CORE_TRACE(...) IG_LOG_(core, trace, __VA_ARGS__)
#define IG_CORE_INFO(...) IG_LOG_(core, info, __VA_ARGS__)
#define IG_CORE_WARN(...) IG_LOG_(core, warn, __VA_ARGS__)
#define IG_CORE_ERROR(...) IG_LOG_(core, err, __VA_ARGS__)
#define IG_CORE_CRITICAL(...) IG_LOG_(core, critical, __VA_ARGS__)

// Client log macros
#define IG_TRACE(...) IG_LOG_(client, trace, __VA_ARGS__)
#define IG_INFO(...) IG_LOG_(client, info, __VA_ARGS__)
#define IG_WARN(...) IG_LOG_(client, warn, __VA_ARGS__)
#define IG_ERROR(...) IG_LOG_(client, err, __VA_ARGS__)
#define IG_CRITICAL(...) IG_LOG_(client, critical, __VA_ARGS__)
