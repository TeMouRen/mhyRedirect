#include "rsa_patch.hpp"

#include "detour_threads.hpp"
#include "detours.h"
#include "il2cpp.hpp"
#include "log.hpp"
#include "pattern_scan.hpp"
#include "rsa_keys.hpp"

#include <atomic>
#include <cstring>
#include <string>
#include <string_view>

namespace
{
using ReadToEndMethod = il2cpp::ManagedString* (*)(void*, void*);

ReadToEndMethod originalReadToEnd = nullptr;
std::wstring publicReplacement;
std::wstring privateReplacement;
std::atomic_uint64_t publicReplaceCount = 0;
std::atomic_uint64_t privateReplaceCount = 0;

bool RestoreNtProtectVirtualMemory()
{
    HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
    if (ntdll == nullptr) return false;

    auto* target = reinterpret_cast<uint8_t*>(GetProcAddress(ntdll, "NtProtectVirtualMemory"));
    const bool wine = GetProcAddress(ntdll, "wine_get_version") != nullptr;
    const char* referenceName = wine ? "NtPulseEvent" : "NtQuerySection";
    auto* reference = reinterpret_cast<const uint8_t*>(GetProcAddress(ntdll, referenceName));
    if (target == nullptr || reference == nullptr) return false;

    constexpr uint8_t kSyscallPrefix[] = { 0x4C, 0x8B, 0xD1, 0xB8 };
    if (std::memcmp(reference, kSyscallPrefix, sizeof(kSyscallPrefix)) != 0)
    {
        logging::Write("Unexpected %s syscall stub layout; refusing to patch ntdll", referenceName);
        return false;
    }

    uint8_t replacement[8] = {};
    std::memcpy(replacement, reference, sizeof(replacement));
    uint32_t serviceId = 0;
    std::memcpy(&serviceId, reference + 4, sizeof(serviceId));
    if (serviceId == 0 || serviceId > 0x1000) return false;
    --serviceId;
    std::memcpy(replacement + 4, &serviceId, sizeof(serviceId));

    DWORD oldProtection = 0;
    if (!VirtualProtect(target, sizeof(replacement), PAGE_EXECUTE_READWRITE, &oldProtection)) return false;
    std::memcpy(target, replacement, sizeof(replacement));
    FlushInstructionCache(GetCurrentProcess(), target, sizeof(replacement));
    DWORD ignored = 0;
    VirtualProtect(target, sizeof(replacement), oldProtection, &ignored);
    logging::Write("Restored NtProtectVirtualMemory syscall stub using %s", referenceName);
    return true;
}

std::wstring LoadReplacement(
    const std::filesystem::path& path,
    rsa_keys::Kind expectedKind,
    std::string_view fallback,
    const char* label)
{
    std::string key = rsa_keys::ReadAsciiKeyFile(path);
    if (key.empty() && !fallback.empty())
    {
        key.assign(fallback);
        logging::Write("%s not found or invalid; using embedded Grasscutter public key", label);
    }
    else if (!key.empty())
    {
        logging::Write("Loaded %s", label);
    }

    std::wstring wide = rsa_keys::ToWideAscii(key);
    if (!wide.empty() && rsa_keys::Classify(wide) != expectedKind)
    {
        logging::Write("%s does not contain the expected RSA XML key type", label);
        if (fallback.empty()) return {};
        wide = rsa_keys::ToWideAscii(fallback);
    }
    return wide;
}

il2cpp::ManagedString* ReadToEndHook(void* instance, void* method)
{
    il2cpp::ManagedString* result = originalReadToEnd(instance, method);
    if (result == nullptr || result->length <= 0 || result->length > 1024 * 1024) return result;

    const std::wstring_view value(result->chars, static_cast<size_t>(result->length));
    const rsa_keys::Kind kind = rsa_keys::Classify(value);
    if (kind == rsa_keys::Kind::None) return result;

    const std::wstring& replacement = kind == rsa_keys::Kind::Private ? privateReplacement : publicReplacement;
    if (replacement.empty()) return result;
    if (!rsa_keys::ReplaceInPlace(result->chars, static_cast<size_t>(result->length), replacement))
    {
        logging::Write(
            "RSA %s replacement length exceeds capacity (%zu > %d)",
            kind == rsa_keys::Kind::Private ? "private" : "public",
            replacement.size(),
            result->length);
        return result;
    }
    result->length = static_cast<int32_t>(replacement.size());

    const uint64_t count = kind == rsa_keys::Kind::Private ? ++privateReplaceCount : ++publicReplaceCount;
    logging::Write(
        "Replaced 4.0 %s RSA XML key through ReadToEnd (#%llu)",
        kind == rsa_keys::Kind::Private ? "private" : "public",
        static_cast<unsigned long long>(count));
    return result;
}
}

namespace rsa_patch
{
bool Install(HMODULE userAssembly, const std::filesystem::path& directory)
{
    publicReplacement = LoadReplacement(
        directory / L"PublicKey.txt",
        rsa_keys::Kind::Public,
        rsa_keys::GrasscutterPublicKey(),
        "PublicKey.txt");
    privateReplacement = LoadReplacement(
        directory / L"PrivateKey.txt",
        rsa_keys::Kind::Private,
        {},
        "PrivateKey.txt");
    if (publicReplacement.empty()) return false;

    if (!RestoreNtProtectVirtualMemory())
    {
        logging::Write("Failed to restore NtProtectVirtualMemory syscall stub");
        return false;
    }

    void* target = pattern_scan::FindFirstExecutable(userAssembly, pattern_scan::kReadToEndPattern);
    if (target == nullptr)
    {
        logging::Write("Failed to find the 4.0 ReadToEnd signature");
        return false;
    }
    logging::Write("Resolved 4.0 ReadToEnd at %p", target);
    if (reinterpret_cast<uintptr_t>(target) % 16 != 0)
        logging::Write("ReadToEnd address is not 16-byte aligned; hook will still be attempted");

    originalReadToEnd = reinterpret_cast<ReadToEndMethod>(target);
    LONG status = DetourTransactionBegin();
    if (status != NO_ERROR) return false;
    detour_threads::UpdateScope threadUpdates;
    status = threadUpdates.EnlistAll();
    if (status == NO_ERROR)
        status = DetourAttach(reinterpret_cast<PVOID*>(&originalReadToEnd), ReadToEndHook);
    if (status != NO_ERROR)
    {
        DetourTransactionAbort();
        logging::Write("ReadToEnd detour attach failed with status %ld", status);
        return false;
    }
    status = DetourTransactionCommit();
    if (status != NO_ERROR)
    {
        logging::Write("ReadToEnd detour commit failed with status %ld", status);
        return false;
    }
    logging::Write("Installed 4.0 ReadToEnd RSA hook");
    return true;
}
}
