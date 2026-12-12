#pragma once

#include <Windows.h>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace pattern_scan
{
using PatternByte = int16_t;
inline constexpr PatternByte kWildcard = -1;

inline constexpr std::array<PatternByte, 31> kReadToEndPattern {
    0x48, 0x89, 0x5C, 0x24, kWildcard,
    0x48, 0x89, 0x74, 0x24, kWildcard,
    0x48, 0x89, 0x7C, 0x24, kWildcard,
    0x41, 0x56, 0x48, 0x83, 0xEC, 0x20,
    0x48, 0x83, 0x79, kWildcard, kWildcard,
    0x48, 0x8B, 0xD9, 0x75, 0x05
};

std::optional<size_t> FindFirst(std::span<const uint8_t> data, std::span<const PatternByte> pattern);
size_t CountMatches(std::span<const uint8_t> data, std::span<const PatternByte> pattern, size_t maximum);
void* FindFirstExecutable(HMODULE module, std::span<const PatternByte> pattern);
}
