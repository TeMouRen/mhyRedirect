#pragma once

#include <cstddef>
#include <filesystem>
#include <string>
#include <string_view>

namespace rsa_keys
{
enum class Kind
{
    None,
    Public,
    Private
};

Kind Classify(std::wstring_view xml);
std::string ReadAsciiKeyFile(const std::filesystem::path& path);
std::wstring ToWideAscii(std::string_view value);
bool ReplaceInPlace(wchar_t* destination, size_t capacity, std::wstring_view replacement);
std::string_view GrasscutterPublicKey();
}
