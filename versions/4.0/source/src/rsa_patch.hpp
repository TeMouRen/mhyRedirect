#pragma once

#include <Windows.h>
#include <filesystem>

namespace rsa_patch
{
bool Install(HMODULE userAssembly, const std::filesystem::path& directory);
}
