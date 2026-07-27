#include "early_guard.hpp"

#include <Windows.h>
#include <array>
#include <string>

namespace
{
std::array<HANDLE, 2> handles { INVALID_HANDLE_VALUE, INVALID_HANDLE_VALUE };
size_t lockedCount = 0;
}

namespace early_guard
{
void AcquireReportModuleLocks()
{
    wchar_t processPath[32768] = {};
    const DWORD length = GetModuleFileNameW(nullptr, processPath, static_cast<DWORD>(std::size(processPath)));
    if (length == 0 || length >= std::size(processPath)) return;

    std::wstring path(processPath, length);
    const size_t slash = path.find_last_of(L"\\/");
    const size_t dot = path.find_last_of(L'.');
    if (slash == std::wstring::npos) return;
    const std::wstring directory = path.substr(0, slash + 1);
    const std::wstring processName = path.substr(slash + 1, dot == std::wstring::npos ? dot : dot - slash - 1);
    const std::wstring pluginDirectory = directory + processName + L"_Data\\Plugins\\";

    const std::array<std::wstring, 2> targets {
        pluginDirectory + L"Astrolabe.dll",
        pluginDirectory + L"MiHoYoMTRSDK.dll"
    };
    for (size_t index = 0; index < targets.size(); ++index)
    {
        handles[index] = CreateFileW(
            targets[index].c_str(), GENERIC_READ | GENERIC_WRITE, 0,
            nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (handles[index] != INVALID_HANDLE_VALUE) ++lockedCount;
    }
}

size_t LockedModuleCount()
{
    return lockedCount;
}
}
