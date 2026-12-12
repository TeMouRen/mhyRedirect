#pragma once

#include <filesystem>

namespace win11_compat
{
bool Enable();
bool Enable(const std::filesystem::path& directory, bool saveLog, bool enableConsole);
}
