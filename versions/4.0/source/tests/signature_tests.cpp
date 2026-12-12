#include "pattern_scan.hpp"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <sstream>
#include <string>
#include <vector>

namespace
{
bool ReadFile(const std::filesystem::path& path, std::string& text)
{
    std::ifstream input(path, std::ios::binary);
    if (!input) return false;
    std::ostringstream buffer;
    buffer << input.rdbuf();
    text = buffer.str();
    return true;
}

bool ExpectContains(std::string_view text, std::string_view needle, const char* message)
{
    if (text.find(needle) != std::string_view::npos) return true;
    std::cerr << "FAIL: " << message << '\n';
    return false;
}

bool RunRedirectSourceGuardRegression()
{
    const auto redirectPath = std::filesystem::path(__FILE__).parent_path().parent_path() / "src" / "redirect.cpp";
    std::string source;
    if (!ReadFile(redirectPath, source))
    {
        std::cerr << "FAIL: Cannot open " << redirectPath.string() << '\n';
        return false;
    }

    bool ok = true;
    ok = ExpectContains(
             source,
             "constexpr uintptr_t kGenshin40SetUrlRva = 0x81D8760;",
             "set_url RVA should stay at 0x81D8760 (VA 0x1881D8760 - image base 0x180000000)")
        && ok;
    ok = ExpectContains(
             source,
             "constexpr uintptr_t kGenshin40InternalSetUrlRva = 0x81D7C40;",
             "InternalSetUrl RVA should stay at 0x81D7C40")
        && ok;
    ok = ExpectContains(
             source,
             "0x48, 0x89, 0x5C, 0x24, 0x08,\n        0x48, 0x89, 0x74, 0x24, 0x10,\n        0x57,\n        0x48, 0x83, 0xEC, 0x20",
             "set_url prologue signature bytes changed")
        && ok;
    ok = ExpectContains(
             source,
             "0x48, 0x89, 0x5C, 0x24, 0x08,\n        0x57,\n        0x48, 0x83, 0xEC, 0x20,\n        0x48, 0x8B, 0xFA,\n        0x48, 0x8B, 0xD9",
             "InternalSetUrl prologue signature bytes changed")
        && ok;
    ok = ExpectContains(
             source,
             "std::memcmp(base + kGenshin40SetUrlRva, setUrlSignature, sizeof(setUrlSignature)) != 0",
             "set_url signature memcmp guard should remain in place")
        && ok;
    ok = ExpectContains(
             source,
             "base + kGenshin40InternalSetUrlRva,\n               internalSetUrlSignature,\n               sizeof(internalSetUrlSignature)) != 0",
             "InternalSetUrl signature memcmp guard should remain in place")
        && ok;
    return ok;
}

int RunReadToEndPackedDllScan(const std::filesystem::path& path)
{
    std::ifstream input(path, std::ios::binary);
    if (!input)
    {
        std::wcerr << L"Cannot open " << path.c_str() << L'\n';
        return 2;
    }
    std::vector<uint8_t> data((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
    const size_t count = pattern_scan::CountMatches(data, pattern_scan::kReadToEndPattern, 2);
    const auto offset = pattern_scan::FindFirst(data, pattern_scan::kReadToEndPattern);
    if (count != 1 || !offset.has_value())
    {
        std::cerr << "Expected exactly one ReadToEnd signature, found " << count << '\n';
        return 1;
    }
    std::cout << "4.0 ReadToEnd signature found once at raw offset 0x" << std::hex << *offset << '\n';
    return 0;
}
}

int wmain(int argc, wchar_t** argv)
{
    if (!RunRedirectSourceGuardRegression()) return 1;
    std::cout << "4.0 direct RVA constants and signature guard definitions match redirect.cpp source\n";

    if (argc == 1) return 0;
    if (argc != 2)
    {
        std::wcerr << L"Usage: signature_tests.exe [UserAssembly.dll]\n";
        return 2;
    }

    return RunReadToEndPackedDllScan(std::filesystem::path(argv[1]));
}
