#include "tool_launch.hpp"

#ifdef _WIN32
#include <Windows.h>
#else
#include <unistd.h>
#endif

namespace game {

bool launchEditorProcess(const wchar_t* flag) {
#ifdef _WIN32
    wchar_t buffer[MAX_PATH] = {};
    if (GetModuleFileNameW(nullptr, buffer, MAX_PATH) == 0) return false;
    std::filesystem::path exe = std::filesystem::path(buffer).parent_path() / "785editor.exe";
    std::error_code ec;
    if (!std::filesystem::exists(exe, ec)) return false;
    std::wstring cmd = L"\"" + exe.wstring() + L"\"";
    if (flag) cmd += std::wstring(L" ") + flag;
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, FALSE, 0, nullptr, exe.parent_path().c_str(), &si, &pi)) return false;
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
    return true;
#else
    (void)flag;
    return false;
#endif
}

} // namespace game
