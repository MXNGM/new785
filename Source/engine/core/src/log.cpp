#include "te/core/log.hpp"

#include <atomic>
#include <chrono>
#include <cstdio>
#include <mutex>
#include <string>

#ifdef _WIN32
#include <Windows.h>
#endif

namespace te::log {
namespace {

std::mutex g_mutex;
std::atomic<Level> g_minLevel{
#if defined(TE_ENABLE_ASSERTS)
    Level::Debug
#else
    Level::Info
#endif
};

const auto g_startTime = std::chrono::steady_clock::now();

constexpr const char* levelName(Level level) {
    switch (level) {
    case Level::Trace: return "TRACE";
    case Level::Debug: return "DEBUG";
    case Level::Info: return "INFO ";
    case Level::Warn: return "WARN ";
    case Level::Error: return "ERROR";
    }
    return "?????";
}

} // namespace

void setMinLevel(Level level) { g_minLevel.store(level, std::memory_order_relaxed); }

Level minLevel() { return g_minLevel.load(std::memory_order_relaxed); }

void write(Level level, std::string_view channel, std::string_view message) {
    const double seconds =
        std::chrono::duration<double>(std::chrono::steady_clock::now() - g_startTime).count();

    std::string line = std::format("[{:9.3f}] {} [{}] {}\n", seconds, levelName(level), channel, message);

    const std::scoped_lock lock(g_mutex);
    std::FILE* out = level >= Level::Warn ? stderr : stdout;
    std::fwrite(line.data(), 1, line.size(), out);
    std::fflush(out);
#ifdef _WIN32
    OutputDebugStringA(line.c_str());
#endif
}

} // namespace te::log
