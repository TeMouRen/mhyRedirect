#include "il2cpp.hpp"
#include "log.hpp"

#include <Windows.h>

#include <cstdint>
#include <cstring>
#include <limits>

namespace
{
using StringNewUtf16Fn = il2cpp::ManagedString* (*)(const wchar_t*, int32_t);

StringNewUtf16Fn stringNewUtf16 = nullptr;
bool directExportResolutionLogged = false;
bool known4ResolutionLogged = false;
bool known4ResolutionFailureLogged = false;

constexpr uintptr_t k4StringNewUtf16Rva = 0x975310;
constexpr uintptr_t k4StringNewUtf16BodyRva = 0x9CCEF0;

template <typename T>
bool ResolveExport(HMODULE module, const char* name, T& output)
{
    output = reinterpret_cast<T>(GetProcAddress(module, name));
    return output != nullptr;
}

bool HasImageRange(HMODULE module, uintptr_t rva, size_t size)
{
    if (module == nullptr || size == 0 || rva > std::numeric_limits<uintptr_t>::max() - size) return false;

    const auto* base = reinterpret_cast<const unsigned char*>(module);
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew <= 0) return false;

    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
    return nt->Signature == IMAGE_NT_SIGNATURE
        && nt->OptionalHeader.Magic == IMAGE_NT_OPTIONAL_HDR64_MAGIC
        && rva + size <= nt->OptionalHeader.SizeOfImage;
}

bool IsExecutableCodeAddressInModule(HMODULE module, const void* address)
{
    if (module == nullptr || address == nullptr) return false;

    const auto* base = reinterpret_cast<const unsigned char*>(module);
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew <= 0) return false;

    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE || nt->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC)
        return false;

    const auto* candidate = reinterpret_cast<const unsigned char*>(address);
    const auto* section = IMAGE_FIRST_SECTION(nt);
    for (WORD index = 0; index < nt->FileHeader.NumberOfSections; ++index, ++section)
    {
        if ((section->Characteristics & IMAGE_SCN_MEM_EXECUTE) == 0) continue;

        const auto* start = base + section->VirtualAddress;
        const size_t size = section->Misc.VirtualSize;
        if (candidate >= start && candidate < start + size) return true;
    }

    return false;
}

void* FollowRelativeJumps(HMODULE module, uintptr_t rva)
{
    if (!HasImageRange(module, rva, 5)) return nullptr;

    auto* current = reinterpret_cast<unsigned char*>(module) + rva;
    for (int depth = 0; depth < 4; ++depth)
    {
        if (current[0] != 0xE9) return current;

        int32_t displacement = 0;
        std::memcpy(&displacement, current + 1, sizeof(displacement));
        auto* next = current + 5 + displacement;
        if (!IsExecutableCodeAddressInModule(module, next)) return nullptr;

        current = next;
    }

    return nullptr;
}

bool ResolveKnown4StringNewUtf16(HMODULE userAssembly)
{
    void* resolved = FollowRelativeJumps(userAssembly, k4StringNewUtf16Rva);
    auto* expected = reinterpret_cast<unsigned char*>(userAssembly) + k4StringNewUtf16BodyRva;
    if (resolved != expected)
    {
        if (!known4ResolutionFailureLogged)
        {
            const uintptr_t actualRva = resolved != nullptr
                ? reinterpret_cast<uintptr_t>(resolved) - reinterpret_cast<uintptr_t>(userAssembly)
                : 0;
            logging::Write(
                "Verified Genshin 4.0 il2cpp_string_new_utf16 RVA mismatch: entry=0x%llX actual_body=0x%llX expected_body=0x%llX",
                static_cast<unsigned long long>(k4StringNewUtf16Rva),
                static_cast<unsigned long long>(actualRva),
                static_cast<unsigned long long>(k4StringNewUtf16BodyRva));
            known4ResolutionFailureLogged = true;
        }
        return false;
    }

    stringNewUtf16 = reinterpret_cast<StringNewUtf16Fn>(
        reinterpret_cast<unsigned char*>(userAssembly) + k4StringNewUtf16Rva);
    return true;
}
}

namespace il2cpp
{
InitializeState Initialize(HMODULE userAssembly)
{
    stringNewUtf16 = nullptr;

    if (ResolveExport(userAssembly, "il2cpp_string_new_utf16", stringNewUtf16))
    {
        if (!directExportResolutionLogged)
        {
            logging::Write("Resolved il2cpp_string_new_utf16 through direct UserAssembly export");
            directExportResolutionLogged = true;
        }
        return InitializeState::Ready;
    }

    if (ResolveKnown4StringNewUtf16(userAssembly))
    {
        if (!known4ResolutionLogged)
        {
            logging::Write("Resolved il2cpp_string_new_utf16 through verified Genshin 4.0 RVA");
            known4ResolutionLogged = true;
        }
        return InitializeState::Ready;
    }

    return InitializeState::Waiting;
}

ManagedString* NewString(std::wstring_view value)
{
    if (stringNewUtf16 == nullptr || value.size() > INT32_MAX) return nullptr;
    return stringNewUtf16(value.data(), static_cast<int32_t>(value.size()));
}
}
