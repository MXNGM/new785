#include "te/core/paths.hpp"

#include <cstdlib>

#ifdef _WIN32
#include <Windows.h>
#endif

namespace te {
namespace fs = std::filesystem;

namespace {
bool isAssetsDir(const fs::path& p) {
    std::error_code ec;
    return fs::is_directory(p / "shaders", ec);
}

fs::path searchUp(fs::path start) {
    for (int i = 0; i < 8 && !start.empty(); ++i) {
        if (isAssetsDir(start / "assets")) {
            return start / "assets";
        }
        if (isAssetsDir(start / "Source" / "assets")) {
            return start / "Source" / "assets";
        }
        if (!start.has_parent_path() || start.parent_path() == start) {
            break;
        }
        start = start.parent_path();
    }
    return {};
}
} // namespace

Result<fs::path> findAssetsDirectory() {
    if (const char* env = std::getenv("TE_ASSETS_DIR"); env && isAssetsDir(env)) {
        return fs::path(env);
    }
    std::error_code ec;
    if (auto p = searchUp(fs::current_path(ec)); !p.empty()) {
        return p;
    }
#ifdef _WIN32
    wchar_t buffer[MAX_PATH] = {};
    if (GetModuleFileNameW(nullptr, buffer, MAX_PATH) > 0) {
        if (auto p = searchUp(fs::path(buffer).parent_path()); !p.empty()) {
            return p;
        }
    }
#endif
    return Error{"Could not find the 'assets' directory (set TE_ASSETS_DIR)"};
}

} // namespace te
