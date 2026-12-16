#include "te/platform/sysinfo.hpp"

#ifdef _WIN32
#include <windows.h>
#include <psapi.h> // PSAPI_VERSION 2: K32GetProcessMemoryInfo lives in kernel32
#endif

namespace te::platform {

u64 processMemoryBytes() noexcept {
#ifdef _WIN32
    PROCESS_MEMORY_COUNTERS pmc{};
    if (K32GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof(pmc))) {
        return pmc.WorkingSetSize;
    }
#endif
    return 0;
}

} // namespace te::platform
