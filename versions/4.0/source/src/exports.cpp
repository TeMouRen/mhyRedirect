#include "exports.hpp"
#include <array>
#include <cstring>
namespace {
constexpr std::array<const char*, 17> kExportNames = {
    "GetFileVersionInfoA", "GetFileVersionInfoByHandle", "GetFileVersionInfoExA", "GetFileVersionInfoExW",
    "GetFileVersionInfoSizeA", "GetFileVersionInfoSizeExA", "GetFileVersionInfoSizeExW", "GetFileVersionInfoSizeW",
    "GetFileVersionInfoW", "VerFindFileA", "VerFindFileW", "VerInstallFileA", "VerInstallFileW",
    "VerLanguageNameA", "VerLanguageNameW", "VerQueryValueA", "VerQueryValueW"
};
}
FARPROC OriginalFuncs_version[17] = {};
namespace exports {
bool Load() {
    if (OriginalFuncs_version[0] != nullptr) return true;
    char systemDirectory[MAX_PATH] = {};
    if (GetSystemDirectoryA(systemDirectory, MAX_PATH) == 0) return false;
    char originalPath[MAX_PATH] = {};
    sprintf_s(originalPath, "%s\\version.dll", systemDirectory);
    HMODULE original = LoadLibraryA(originalPath);
    if (original == nullptr) return false;
    std::array<FARPROC, 17> resolved = {};
    for (size_t i = 0; i < kExportNames.size(); ++i) {
        resolved[i] = GetProcAddress(original, kExportNames[i]);
        if (resolved[i] == nullptr) return false;
    }
    memcpy(OriginalFuncs_version, resolved.data(), sizeof(OriginalFuncs_version));
    return true;
}
}
