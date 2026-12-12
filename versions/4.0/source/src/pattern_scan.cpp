#include "pattern_scan.hpp"

#include <algorithm>

namespace
{
bool MatchesAt(std::span<const uint8_t> data, std::span<const pattern_scan::PatternByte> pattern, size_t offset)
{
    for (size_t index = 0; index < pattern.size(); ++index)
    {
        if (pattern[index] != pattern_scan::kWildcard
            && data[offset + index] != static_cast<uint8_t>(pattern[index]))
            return false;
    }
    return true;
}
}

namespace pattern_scan
{
std::optional<size_t> FindFirst(std::span<const uint8_t> data, std::span<const PatternByte> pattern)
{
    if (pattern.empty() || data.size() < pattern.size()) return std::nullopt;
    for (size_t offset = 0; offset <= data.size() - pattern.size(); ++offset)
    {
        if (MatchesAt(data, pattern, offset)) return offset;
    }
    return std::nullopt;
}

size_t CountMatches(std::span<const uint8_t> data, std::span<const PatternByte> pattern, size_t maximum)
{
    if (maximum == 0 || pattern.empty() || data.size() < pattern.size()) return 0;
    size_t count = 0;
    for (size_t offset = 0; offset <= data.size() - pattern.size(); ++offset)
    {
        if (!MatchesAt(data, pattern, offset)) continue;
        if (++count >= maximum) break;
    }
    return count;
}

void* FindFirstExecutable(HMODULE module, std::span<const PatternByte> pattern)
{
    if (module == nullptr) return nullptr;
    auto* base = reinterpret_cast<uint8_t*>(module);
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew <= 0) return nullptr;
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE || nt->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC)
        return nullptr;

    const IMAGE_SECTION_HEADER* section = IMAGE_FIRST_SECTION(nt);
    for (WORD index = 0; index < nt->FileHeader.NumberOfSections; ++index, ++section)
    {
        if ((section->Characteristics & IMAGE_SCN_MEM_EXECUTE) == 0 || section->Misc.VirtualSize == 0) continue;
        std::span<const uint8_t> bytes(base + section->VirtualAddress, section->Misc.VirtualSize);
        const auto offset = FindFirst(bytes, pattern);
        if (offset.has_value()) return base + section->VirtualAddress + *offset;
    }
    return nullptr;
}
}
