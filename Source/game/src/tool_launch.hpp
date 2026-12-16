#pragma once

#include <filesystem>

namespace game {

bool launchEditorProcess(const wchar_t* flag); // flag: nullptr, L"--generator", L"--world-creator"

}
