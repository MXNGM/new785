#pragma once

// Logging. NOT for hot paths (std::format allocates): use it for init, loading,
// errors and rare events. Thread-safe.

#include <format>
#include <string_view>

namespace te::log {

enum class Level : unsigned char { Trace, Debug, Info, Warn, Error };

void write(Level level, std::string_view channel, std::string_view message);
void setMinLevel(Level level);
[[nodiscard]] Level minLevel();

} // namespace te::log

#define TE_LOG_IMPL(level, channel, ...)                                                           \
    do {                                                                                           \
        if ((level) >= ::te::log::minLevel())                                                      \
            ::te::log::write((level), (channel), std::format(__VA_ARGS__));                        \
    } while (0)

#define TE_LOG_TRACE(channel, ...) TE_LOG_IMPL(::te::log::Level::Trace, channel, __VA_ARGS__)
#define TE_LOG_DEBUG(channel, ...) TE_LOG_IMPL(::te::log::Level::Debug, channel, __VA_ARGS__)
#define TE_LOG_INFO(channel, ...) TE_LOG_IMPL(::te::log::Level::Info, channel, __VA_ARGS__)
#define TE_LOG_WARN(channel, ...) TE_LOG_IMPL(::te::log::Level::Warn, channel, __VA_ARGS__)
#define TE_LOG_ERROR(channel, ...) TE_LOG_IMPL(::te::log::Level::Error, channel, __VA_ARGS__)
