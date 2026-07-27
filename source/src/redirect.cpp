#include "redirect.hpp"

#include <Windows.h>
#include "detours.h"
#include "detour_threads.hpp"
#include "il2cpp.hpp"
#include "log.hpp"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cstring>
#include <cwctype>
#include <cwchar>
#include <string>
#include <string_view>
#include <vector>

namespace
{
using StringMethod = void (*)(void*, il2cpp::ManagedString*, const void*);
using GetUrlMethod = il2cpp::ManagedString* (*)(void*, const void*);
using BrowserLoadMethod = void (*)(void*, il2cpp::ManagedString*, bool, const void*);
using BeginWebRequestMethod = void* (*)(void*, const void*);
using SendWebRequestMethod = void* (*)(void*, const void*);
using MultiByteToWideCharMethod = int (WINAPI*)(UINT, DWORD, LPCCH, int, LPWSTR, int);
using WideCharToMultiByteMethod = int (WINAPI*)(UINT, DWORD, LPCWCH, int, LPSTR, int, LPCCH, LPBOOL);

enum class NativeRewriteResult
{
    Passthrough,
    Rewritten,
    Fatal
};

constexpr size_t kMaxRedirectUrlLength = 32768;
constexpr uintptr_t kGenshin40SetUrlRva = 0x81D8760;
constexpr uintptr_t kGenshin40InternalSetUrlRva = 0x81D7C40;

StringMethod unitySetUrl = nullptr;
StringMethod unityInternalSetUrl = nullptr;
GetUrlMethod unityGetUrl = nullptr;
BrowserLoadMethod browserLoadUrl = nullptr;
BeginWebRequestMethod unityBeginWebRequest = nullptr;
SendWebRequestMethod unitySendWebRequest = nullptr;
MultiByteToWideCharMethod processMultiByteToWideChar = ::MultiByteToWideChar;
WideCharToMultiByteMethod processWideCharToMultiByte = ::WideCharToMultiByte;
const void* unityGetUrlMethodInfo = nullptr;
const void* unitySetUrlMethodInfo = nullptr;
std::wstring redirectBase;
std::wstring redirectHost;
std::string redirectBaseUtf8;
std::string redirectHostUtf8;
std::vector<std::wstring> whitelistDomains;
std::vector<std::wstring> redirectDomains;
std::vector<std::string> whitelistDomainsUtf8;
std::vector<std::string> redirectDomainsUtf8;
std::atomic_uint64_t redirectCount = 0;
std::atomic_bool nativeFallbackEnabled = false;
thread_local bool nativeFallbackActive = false;

class NativeFallbackScope
{
public:
    NativeFallbackScope()
        : previous_(nativeFallbackActive)
    {
        nativeFallbackActive = true;
    }

    ~NativeFallbackScope()
    {
        nativeFallbackActive = previous_;
    }

private:
    bool previous_;
};

std::wstring Utf8ToWide(const std::string& value)
{
    if (value.empty()) return {};
    const int length = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, value.data(), static_cast<int>(value.size()), nullptr, 0);
    if (length <= 0) return {};
    std::wstring result(static_cast<size_t>(length), L'\0');
    if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, value.data(), static_cast<int>(value.size()), result.data(), length) != length) return {};
    return result;
}

std::wstring Lowercase(std::wstring value)
{
    std::transform(value.begin(), value.end(), value.begin(), [](wchar_t c) { return static_cast<wchar_t>(std::towlower(c)); });
    return value;
}

std::string Lowercase(std::string value)
{
    std::transform(value.begin(), value.end(), value.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return value;
}

std::string NormalizeDomainUtf8(std::string value)
{
    value = Lowercase(std::move(value));
    while (!value.empty() && value.front() == '.') value.erase(value.begin());
    while (!value.empty() && value.back() == '.') value.pop_back();
    return value;
}

bool StartsWithHttp(std::wstring_view value)
{
    return value.starts_with(L"http://") || value.starts_with(L"https://");
}

bool StartsWithHttp(std::string_view value)
{
    return value.starts_with("http://") || value.starts_with("https://");
}

std::wstring ExtractHost(std::wstring_view url)
{
    const size_t scheme = url.find(L"://");
    if (scheme == std::wstring_view::npos) return {};
    const size_t start = scheme + 3;
    size_t end = url.find_first_of(L"/?#", start);
    if (end == std::wstring_view::npos) end = url.size();
    std::wstring_view authority = url.substr(start, end - start);
    const size_t userInfo = authority.rfind(L'@');
    if (userInfo != std::wstring_view::npos) authority.remove_prefix(userInfo + 1);
    if (!authority.empty() && authority.front() == L'[')
    {
        const size_t closing = authority.find(L']');
        if (closing != std::wstring_view::npos) return Lowercase(std::wstring(authority.substr(1, closing - 1)));
    }
    const size_t port = authority.rfind(L':');
    if (port != std::wstring_view::npos) authority = authority.substr(0, port);
    return Lowercase(std::wstring(authority));
}

std::string ExtractHost(std::string_view url)
{
    const size_t scheme = url.find("://");
    if (scheme == std::string_view::npos) return {};
    const size_t start = scheme + 3;
    size_t end = url.find_first_of("/?#", start);
    if (end == std::string_view::npos) end = url.size();
    std::string_view authority = url.substr(start, end - start);
    const size_t userInfo = authority.rfind('@');
    if (userInfo != std::string_view::npos) authority.remove_prefix(userInfo + 1);
    if (!authority.empty() && authority.front() == '[')
    {
        const size_t closing = authority.find(']');
        if (closing != std::string_view::npos) return Lowercase(std::string(authority.substr(1, closing - 1)));
    }
    const size_t port = authority.rfind(':');
    if (port != std::string_view::npos) authority = authority.substr(0, port);
    return Lowercase(std::string(authority));
}

bool DomainMatches(std::wstring_view host, std::wstring_view domain)
{
    if (host == domain) return true;
    return host.size() > domain.size()
        && host.ends_with(domain)
        && host[host.size() - domain.size() - 1] == L'.';
}

bool DomainMatches(std::string_view host, std::string_view domain)
{
    if (host == domain) return true;
    return host.size() > domain.size()
        && host.ends_with(domain)
        && host[host.size() - domain.size() - 1] == '.';
}

bool MatchesAny(std::wstring_view host, const std::vector<std::wstring>& domains)
{
    return std::any_of(domains.begin(), domains.end(), [host](const std::wstring& domain) { return DomainMatches(host, domain); });
}

bool MatchesAny(std::string_view host, const std::vector<std::string>& domains)
{
    return std::any_of(domains.begin(), domains.end(), [host](const std::string& domain) { return DomainMatches(host, domain); });
}

bool IsLoopbackHost(std::wstring_view host)
{
    if (host == L"localhost" || host == L"::1") return true;
    if (!host.starts_with(L"127.")) return false;

    size_t start = 4;
    for (int component = 0; component < 3; ++component)
    {
        const size_t end = component == 2 ? host.size() : host.find(L'.', start);
        if (end == std::wstring_view::npos || end == start) return false;
        unsigned int value = 0;
        for (size_t index = start; index < end; ++index)
        {
            if (host[index] < L'0' || host[index] > L'9') return false;
            value = value * 10 + static_cast<unsigned int>(host[index] - L'0');
            if (value > 255) return false;
        }
        start = end + 1;
    }
    return start == host.size() + 1;
}

bool IsLoopbackHost(std::string_view host)
{
    if (host == "localhost" || host == "::1") return true;
    if (!host.starts_with("127.")) return false;

    size_t start = 4;
    for (int component = 0; component < 3; ++component)
    {
        const size_t end = component == 2 ? host.size() : host.find('.', start);
        if (end == std::string_view::npos || end == start) return false;
        unsigned int value = 0;
        for (size_t index = start; index < end; ++index)
        {
            if (host[index] < '0' || host[index] > '9') return false;
            value = value * 10 + static_cast<unsigned int>(host[index] - '0');
            if (value > 255) return false;
        }
        start = end + 1;
    }
    return start == host.size() + 1;
}

std::wstring ManagedToWide(const il2cpp::ManagedString* value)
{
    if (value == nullptr || value->length <= 0) return {};
    return std::wstring(value->chars, value->chars + value->length);
}

std::wstring UrlForLog(std::wstring_view url)
{
    size_t end = url.find_first_of(L"?#");
    if (end == std::wstring_view::npos) end = url.size();
    return std::wstring(url.substr(0, end));
}

std::string UrlForLog(std::string_view url)
{
    size_t end = url.find_first_of("?#");
    if (end == std::string_view::npos) end = url.size();
    return std::string(url.substr(0, end));
}

void DisableNativeFallback(const char* reason)
{
    const bool wasEnabled = nativeFallbackEnabled.exchange(false);
    if (wasEnabled) logging::Write("Disabled native redirect fallback: %s", reason);
}

bool InitializeRedirectSettings(const config::Settings& settings)
{
    redirectBaseUtf8 = settings.redirectUrl;
    redirectHostUtf8 = ExtractHost(redirectBaseUtf8);
    redirectBase = Utf8ToWide(settings.redirectUrl);
    redirectHost = ExtractHost(redirectBase);
    if (redirectBase.empty() || redirectHost.empty() || redirectBaseUtf8.empty() || redirectHostUtf8.empty())
    {
        logging::Write("redirect_url is not valid UTF-8 or has no host");
        return false;
    }

    whitelistDomains.clear();
    redirectDomains.clear();
    whitelistDomainsUtf8.clear();
    redirectDomainsUtf8.clear();
    for (const auto& domain : settings.whitelistDomains)
    {
        std::string normalized = NormalizeDomainUtf8(domain);
        std::wstring wide = Utf8ToWide(normalized);
        if (!normalized.empty()) whitelistDomainsUtf8.push_back(normalized);
        if (!wide.empty()) whitelistDomains.push_back(Lowercase(std::move(wide)));
    }
    for (const auto& domain : settings.redirectDomains)
    {
        std::string normalized = NormalizeDomainUtf8(domain);
        std::wstring wide = Utf8ToWide(normalized);
        if (!normalized.empty()) redirectDomainsUtf8.push_back(normalized);
        if (!wide.empty()) redirectDomains.push_back(Lowercase(std::move(wide)));
    }
    return true;
}

NativeRewriteResult RewriteUrl(std::wstring_view original, const char* source, std::wstring& replacement)
{
    if (original.empty() || original.size() > kMaxRedirectUrlLength || !StartsWithHttp(original)) return NativeRewriteResult::Passthrough;
    if (redirectBase.empty() || redirectHost.empty()) return NativeRewriteResult::Fatal;

    const std::wstring host = ExtractHost(original);
    if (host.empty() || host == redirectHost || IsLoopbackHost(host) || MatchesAny(host, whitelistDomains)) return NativeRewriteResult::Passthrough;
    if (!redirectDomains.empty() && !MatchesAny(host, redirectDomains)) return NativeRewriteResult::Passthrough;

    const size_t scheme = original.find(L"://");
    size_t suffix = original.find_first_of(L"/?#", scheme + 3);
    if (suffix == std::wstring_view::npos) suffix = original.size();
    if (redirectBase.size() + original.substr(suffix).size() > kMaxRedirectUrlLength) return NativeRewriteResult::Fatal;

    replacement.assign(redirectBase);
    replacement.append(original.substr(suffix));
    const auto count = ++redirectCount;
    const std::wstring originalForLog = UrlForLog(original);
    const std::wstring replacementForLog = UrlForLog(replacement);
    logging::Write(
        "%s redirected request #%llu: %ls -> %ls",
        source,
        static_cast<unsigned long long>(count),
        originalForLog.c_str(),
        replacementForLog.c_str());
    return NativeRewriteResult::Rewritten;
}

NativeRewriteResult RewriteUrl(std::string_view original, const char* source, std::string& replacement)
{
    if (original.empty() || original.size() > kMaxRedirectUrlLength || !StartsWithHttp(original)) return NativeRewriteResult::Passthrough;
    if (redirectBaseUtf8.empty() || redirectHostUtf8.empty()) return NativeRewriteResult::Fatal;

    const std::string host = ExtractHost(original);
    if (host.empty() || host == redirectHostUtf8 || IsLoopbackHost(host) || MatchesAny(host, whitelistDomainsUtf8)) return NativeRewriteResult::Passthrough;
    if (!redirectDomainsUtf8.empty() && !MatchesAny(host, redirectDomainsUtf8)) return NativeRewriteResult::Passthrough;

    const size_t scheme = original.find("://");
    size_t suffix = original.find_first_of("/?#", scheme + 3);
    if (suffix == std::string_view::npos) suffix = original.size();
    if (redirectBaseUtf8.size() + original.substr(suffix).size() > kMaxRedirectUrlLength) return NativeRewriteResult::Fatal;

    replacement.assign(redirectBaseUtf8);
    replacement.append(original.substr(suffix));
    const auto count = ++redirectCount;
    const std::string originalForLog = UrlForLog(original);
    const std::string replacementForLog = UrlForLog(replacement);
    logging::Write(
        "%s redirected request #%llu: %s -> %s",
        source,
        static_cast<unsigned long long>(count),
        originalForLog.c_str(),
        replacementForLog.c_str());
    return NativeRewriteResult::Rewritten;
}

NativeRewriteResult RewriteMultibyteInput(LPCCH source, int sourceLength, std::string& replacement, int& replacementLength)
{
    if (source == nullptr || sourceLength == 0) return NativeRewriteResult::Passthrough;
    if (sourceLength < -1) return NativeRewriteResult::Passthrough;

    size_t length = 0;
    bool hasTerminator = false;
    if (sourceLength == -1)
    {
        length = std::char_traits<char>::length(source);
        hasTerminator = true;
    }
    else
    {
        length = static_cast<size_t>(sourceLength);
        if (length > 0 && source[length - 1] == '\0')
        {
            hasTerminator = true;
            --length;
        }
    }
    if (length == 0 || length > kMaxRedirectUrlLength) return NativeRewriteResult::Passthrough;
    const std::string_view original(source, length);
    if (original.find('\0') != std::string_view::npos) return NativeRewriteResult::Passthrough;

    const NativeRewriteResult result = RewriteUrl(original, "MultiByteToWideChar", replacement);
    if (result != NativeRewriteResult::Rewritten) return result;
    replacementLength = sourceLength == -1 ? -1 : static_cast<int>(replacement.size() + (hasTerminator ? 1 : 0));
    return NativeRewriteResult::Rewritten;
}

NativeRewriteResult RewriteWideInput(LPCWCH source, int sourceLength, std::wstring& replacement, int& replacementLength)
{
    if (source == nullptr || sourceLength == 0) return NativeRewriteResult::Passthrough;
    if (sourceLength < -1) return NativeRewriteResult::Passthrough;

    size_t length = 0;
    bool hasTerminator = false;
    if (sourceLength == -1)
    {
        length = std::char_traits<wchar_t>::length(source);
        hasTerminator = true;
    }
    else
    {
        length = static_cast<size_t>(sourceLength);
        if (length > 0 && source[length - 1] == L'\0')
        {
            hasTerminator = true;
            --length;
        }
    }
    if (length == 0 || length > kMaxRedirectUrlLength) return NativeRewriteResult::Passthrough;
    const std::wstring_view original(source, length);
    if (original.find(L'\0') != std::wstring_view::npos) return NativeRewriteResult::Passthrough;

    const NativeRewriteResult result = RewriteUrl(original, "WideCharToMultiByte", replacement);
    if (result != NativeRewriteResult::Rewritten) return result;
    replacementLength = sourceLength == -1 ? -1 : static_cast<int>(replacement.size() + (hasTerminator ? 1 : 0));
    return NativeRewriteResult::Rewritten;
}

void LogRequestUrl(const char* source, void* instance, il2cpp::ManagedString* value)
{
    const std::wstring url = UrlForLog(ManagedToWide(value));
    logging::Write("%s %p -> %ls", source, instance, url.empty() ? L"<no-url>" : url.c_str());
}

il2cpp::ManagedString* RedirectString(il2cpp::ManagedString* value, const char* source)
{
    if (value == nullptr || value->length <= 0 || value->length > 32768) return value;
    const std::wstring_view original(value->chars, static_cast<size_t>(value->length));
    std::wstring replacement;
    if (RewriteUrl(original, source, replacement) != NativeRewriteResult::Rewritten) return value;

    auto* managed = il2cpp::NewString(replacement);
    if (managed != nullptr) return managed;
    logging::Write("%s failed to allocate replacement URL string", source);
    return value;
}

il2cpp::ManagedString* EnforceRequestUrl(const char* source, void* instance)
{
    if (unityGetUrl == nullptr || unityGetUrlMethodInfo == nullptr) return nullptr;

    il2cpp::ManagedString* finalUrl = unityGetUrl(instance, unityGetUrlMethodInfo);
    il2cpp::ManagedString* redirected = RedirectString(finalUrl, source);
    if (redirected != finalUrl && unitySetUrl != nullptr && unitySetUrlMethodInfo != nullptr)
    {
        unitySetUrl(instance, redirected, unitySetUrlMethodInfo);
        finalUrl = unityGetUrl(instance, unityGetUrlMethodInfo);
    }

    LogRequestUrl(source, instance, finalUrl);
    return finalUrl;
}

void UnitySetUrlHook(void* instance, il2cpp::ManagedString* value, const void* method)
{
    il2cpp::ManagedString* redirected = RedirectString(value, "UnityWebRequest.set_url");
    unitySetUrl(instance, redirected, method);
    if (redirected != value) EnforceRequestUrl("UnityWebRequest.set_url", instance);
}

void UnityInternalSetUrlHook(void* instance, il2cpp::ManagedString* value, const void* method)
{
    il2cpp::ManagedString* redirected = RedirectString(value, "UnityWebRequest.InternalSetUrl");
    unityInternalSetUrl(instance, redirected, method);
    if (redirected != value) EnforceRequestUrl("UnityWebRequest.InternalSetUrl", instance);
}

void BrowserLoadUrlHook(void* instance, il2cpp::ManagedString* value, bool force, const void* method)
{
    browserLoadUrl(instance, RedirectString(value, "Browser.LoadURL"), force, method);
}

void* BeginWebRequestHook(void* instance, const void* method)
{
    EnforceRequestUrl("UnityWebRequest.BeginWebRequest", instance);
    return unityBeginWebRequest(instance, method);
}

void* SendWebRequestHook(void* instance, const void* method)
{
    EnforceRequestUrl("UnityWebRequest.SendWebRequest", instance);
    return unitySendWebRequest(instance, method);
}

int WINAPI MultiByteToWideCharHook(UINT codePage, DWORD flags, LPCCH source, int sourceLength, LPWSTR destination, int destinationLength)
{
    if (!nativeFallbackEnabled.load() || nativeFallbackActive) return processMultiByteToWideChar(codePage, flags, source, sourceLength, destination, destinationLength);

    NativeFallbackScope scope;
    std::string replacement;
    int replacementLength = sourceLength;
    const NativeRewriteResult result = RewriteMultibyteInput(source, sourceLength, replacement, replacementLength);
    if (result == NativeRewriteResult::Fatal)
    {
        DisableNativeFallback("MultiByteToWideChar rewrite failed");
        return processMultiByteToWideChar(codePage, flags, source, sourceLength, destination, destinationLength);
    }
    if (result != NativeRewriteResult::Rewritten) return processMultiByteToWideChar(codePage, flags, source, sourceLength, destination, destinationLength);
    return processMultiByteToWideChar(codePage, flags, replacement.c_str(), replacementLength, destination, destinationLength);
}

int WINAPI WideCharToMultiByteHook(UINT codePage, DWORD flags, LPCWCH source, int sourceLength, LPSTR destination, int destinationLength, LPCCH defaultChar, LPBOOL usedDefaultChar)
{
    if (!nativeFallbackEnabled.load() || nativeFallbackActive) return processWideCharToMultiByte(codePage, flags, source, sourceLength, destination, destinationLength, defaultChar, usedDefaultChar);

    NativeFallbackScope scope;
    std::wstring replacement;
    int replacementLength = sourceLength;
    const NativeRewriteResult result = RewriteWideInput(source, sourceLength, replacement, replacementLength);
    if (result == NativeRewriteResult::Fatal)
    {
        DisableNativeFallback("WideCharToMultiByte rewrite failed");
        return processWideCharToMultiByte(codePage, flags, source, sourceLength, destination, destinationLength, defaultChar, usedDefaultChar);
    }
    if (result != NativeRewriteResult::Rewritten) return processWideCharToMultiByte(codePage, flags, source, sourceLength, destination, destinationLength, defaultChar, usedDefaultChar);
    return processWideCharToMultiByte(codePage, flags, replacement.c_str(), replacementLength, destination, destinationLength, defaultChar, usedDefaultChar);
}

bool ResolveTargets()
{
    unitySetUrl = nullptr;
    unityInternalSetUrl = nullptr;
    unityGetUrl = nullptr;
    unityBeginWebRequest = nullptr;
    unitySendWebRequest = nullptr;
    browserLoadUrl = nullptr;
    unityGetUrlMethodInfo = nullptr;
    unitySetUrlMethodInfo = nullptr;

    HMODULE userAssembly = GetModuleHandleW(L"UserAssembly.dll");
    if (userAssembly == nullptr) return false;

    constexpr unsigned char setUrlSignature[] {
        0x48, 0x89, 0x5C, 0x24, 0x08,
        0x48, 0x89, 0x74, 0x24, 0x10,
        0x57,
        0x48, 0x83, 0xEC, 0x20
    };
    constexpr unsigned char internalSetUrlSignature[] {
        0x48, 0x89, 0x5C, 0x24, 0x08,
        0x57,
        0x48, 0x83, 0xEC, 0x20,
        0x48, 0x8B, 0xFA,
        0x48, 0x8B, 0xD9
    };

    const auto* base = reinterpret_cast<const unsigned char*>(userAssembly);
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew <= 0) return false;
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE || nt->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC)
        return false;
    if (kGenshin40SetUrlRva + sizeof(setUrlSignature) > nt->OptionalHeader.SizeOfImage
        || kGenshin40InternalSetUrlRva + sizeof(internalSetUrlSignature) > nt->OptionalHeader.SizeOfImage)
        return false;
    if (std::memcmp(base + kGenshin40SetUrlRva, setUrlSignature, sizeof(setUrlSignature)) != 0
        || std::memcmp(
               base + kGenshin40InternalSetUrlRva,
               internalSetUrlSignature,
               sizeof(internalSetUrlSignature)) != 0)
    {
        logging::Write("Genshin 4.0 direct URL hook signatures did not match");
        return false;
    }

    unitySetUrl = reinterpret_cast<StringMethod>(
        const_cast<unsigned char*>(base) + kGenshin40SetUrlRva);
    unityInternalSetUrl = reinterpret_cast<StringMethod>(
        const_cast<unsigned char*>(base) + kGenshin40InternalSetUrlRva);
    logging::Write("Resolved Genshin 4.0 URL hooks through verified direct RVAs");
    return true;
}

bool AttachHooks()
{
    LONG status = DetourTransactionBegin();
    if (status != NO_ERROR) return false;
    detour_threads::UpdateScope threadUpdates;
    status = threadUpdates.EnlistAll();
    if (status == NO_ERROR && unitySetUrl != nullptr)
        status = DetourAttach(reinterpret_cast<PVOID*>(&unitySetUrl), UnitySetUrlHook);
    if (status == NO_ERROR && unityInternalSetUrl != nullptr)
        status = DetourAttach(reinterpret_cast<PVOID*>(&unityInternalSetUrl), UnityInternalSetUrlHook);
    if (status == NO_ERROR && unityBeginWebRequest != nullptr)
        status = DetourAttach(reinterpret_cast<PVOID*>(&unityBeginWebRequest), BeginWebRequestHook);
    if (status == NO_ERROR && unitySendWebRequest != nullptr)
        status = DetourAttach(reinterpret_cast<PVOID*>(&unitySendWebRequest), SendWebRequestHook);
    if (status == NO_ERROR && browserLoadUrl != nullptr) status = DetourAttach(reinterpret_cast<PVOID*>(&browserLoadUrl), BrowserLoadUrlHook);
    if (status != NO_ERROR)
    {
        DetourTransactionAbort();
        logging::Write("Detour attach failed with status %ld", status);
        return false;
    }
    status = DetourTransactionCommit();
    if (status != NO_ERROR)
    {
        logging::Write("Detour commit failed with status %ld", status);
        return false;
    }
    return true;
}

bool AttachNativeFallbackHooks()
{
    LONG status = DetourTransactionBegin();
    if (status != NO_ERROR) return false;
    detour_threads::UpdateScope threadUpdates;
    status = threadUpdates.EnlistAll();
    if (status == NO_ERROR) status = DetourAttach(reinterpret_cast<PVOID*>(&processMultiByteToWideChar), MultiByteToWideCharHook);
    if (status == NO_ERROR) status = DetourAttach(reinterpret_cast<PVOID*>(&processWideCharToMultiByte), WideCharToMultiByteHook);
    if (status != NO_ERROR)
    {
        DetourTransactionAbort();
        logging::Write("Native fallback detour attach failed with status %ld", status);
        return false;
    }
    status = DetourTransactionCommit();
    if (status != NO_ERROR)
    {
        logging::Write("Native fallback detour commit failed with status %ld", status);
        return false;
    }
    nativeFallbackEnabled.store(true);
    return true;
}
}

namespace redirect
{
bool Install(const config::Settings& settings)
{
    if (!InitializeRedirectSettings(settings)) return false;

    if (!ResolveTargets())
    {
        logging::Write(
            "Resolve failed: set_url=%p get_url=%p InternalSetUrl=%p BeginWebRequest=%p SendWebRequest=%p Browser.LoadURL=%p",
            unitySetUrl,
            unityGetUrl,
            unityInternalSetUrl,
            unityBeginWebRequest,
            unitySendWebRequest,
            browserLoadUrl);
        return false;
    }
    logging::Write(
        "Resolved URL hooks: set_url=%p get_url=%p InternalSetUrl=%p BeginWebRequest=%p SendWebRequest=%p Browser.LoadURL=%p",
        unitySetUrl,
        unityGetUrl,
        unityInternalSetUrl,
        unityBeginWebRequest,
        unitySendWebRequest,
        browserLoadUrl);

    if (!AttachHooks()) return false;
    logging::Write("Installed URL hooks; target=%s", settings.redirectUrl.c_str());
    return true;
}

bool InstallNativeFallback(const config::Settings& settings)
{
    if (!InitializeRedirectSettings(settings)) return false;
    if (!AttachNativeFallbackHooks()) return false;
    logging::Write("Installed native redirect fallback; target=%s", settings.redirectUrl.c_str());
    return true;
}
}
