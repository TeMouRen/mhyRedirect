#pragma once

#include <Windows.h>

#include <filesystem>

namespace rsa_patch
{
struct Options
{
    bool hookSdkEncrypt = true;
    bool hookFromXmlString = true;
};

bool Install(HMODULE userAssembly, const std::filesystem::path& gameDirectory, const Options& options);
}
