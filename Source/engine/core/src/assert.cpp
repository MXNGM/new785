#include "te/core/assert.hpp"

#include "te/core/log.hpp"

#include <cstdlib>

#ifdef _WIN32
#include <Windows.h>
#endif

namespace te::detail {

void assertFailed(const char* expression, const char* message, const char* file, int line) {
    log::write(log::Level::Error, "assert",
               std::format("{}({}): ASSERT FAILED: {}{}{}", file, line, expression, message ? " - " : "",
                           message ? message : ""));
#ifdef _WIN32
    if (IsDebuggerPresent()) {
        __debugbreak();
    }
#endif
    std::abort();
}

} // namespace te::detail
