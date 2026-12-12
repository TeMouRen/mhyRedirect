#include "redirect.hpp"

#include <Windows.h>
#include "detours.h"
#include "detour_threads.hpp"
#include "il2cpp.hpp"
#include "log.hpp"

#include <algorithm>
#include <atomic>
#include <cwctype>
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

StringMethod unitySetUrl = nullptr;
StringMethod unityInternalSetUrl = nullptr;
GetUrlMethod unityGetUrl = nullptr;
BrowserLoadMethod browserLoadUrl = nullptr;
BeginWebRequestMethod unityBeginWebRequest = nullptr;
SendWebRequestMethod unitySendWebRequest = nullptr;
const void* unityGetUrlMethodInfo = nullptr;
const void* unitySetUrlMethodInfo = nullptr;
std::wstring redirectBase;
std::wstring redirectHost;
std::vector<std::wstring> whitelistDomains;
std::vector<std::wstring> redirectDomains;
std::atomic_uint64_t redirectCount = 0;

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

bool StartsWithHttp(std::wstring_view value)
{
    return value.starts_with(L"http://") || value.starts_with(L"https://");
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

bool DomainMatches(std::wstring_view host, std::wstring_view domain)
{
    if (host == domain) return true;
    return host.size() > domain.size()
        && host.ends_with(domain)
        && host[host.size() - domain.size() - 1] == L'.';
}

bool MatchesAny(std::wstring_view host, const std::vector<std::wstring>& domains)
{
    return std::any_of(domains.begin(), domains.end(), [host](const std::wstring& domain) { return DomainMatches(host, domain); });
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

void LogRequestUrl(const char* source, void* instance, il2cpp::ManagedString* value)
{
    const std::wstring url = UrlForLog(ManagedToWide(value));
    logging::Write("%s %p -> %ls", source, instance, url.empty() ? L"<no-url>" : url.c_str());
}

il2cpp::ManagedString* RedirectString(il2cpp::ManagedString* value, const char* source)
{
    if (value == nullptr || value->length <= 0 || value->length > 32768) return value;
    const std::wstring_view original(value->chars, static_cast<size_t>(value->length));
    if (!StartsWithHttp(original)) return value;
    const std::wstring host = ExtractHost(original);
    if (host.empty() || host == redirectHost || IsLoopbackHost(host) || MatchesAny(host, whitelistDomains)) return value;
    if (!redirectDomains.empty() && !MatchesAny(host, redirectDomains)) return value;

    const size_t scheme = original.find(L"://");
    size_t suffix = original.find_first_of(L"/?#", scheme + 3);
    if (suffix == std::wstring_view::npos) suffix = original.size();
    std::wstring replacement = redirectBase;
    replacement.append(original.substr(suffix));
    auto* managed = il2cpp::NewString(replacement);
    if (managed != nullptr)
    {
        const auto count = ++redirectCount;
        const std::wstring originalForLog = UrlForLog(original);
        const std::wstring replacementForLog = UrlForLog(replacement);
        logging::Write(
            "%s redirected request #%llu: %ls -> %ls",
            source,
            static_cast<unsigned long long>(count),
            originalForLog.c_str(),
            replacementForLog.c_str());
        return managed;
    }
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

    const il2cpp::ResolvedMethod setUrl = il2cpp::FindMethodDetails(
        "UnityEngine.UnityWebRequestModule.dll", "UnityEngine.Networking", "UnityWebRequest", "set_url", 1);
    if (setUrl.methodPointer == nullptr || setUrl.methodInfo == nullptr) return false;
    unitySetUrl = reinterpret_cast<StringMethod>(setUrl.methodPointer);
    unitySetUrlMethodInfo = setUrl.methodInfo;

    const il2cpp::ResolvedMethod getUrl = il2cpp::FindMethodDetails(
        "UnityEngine.UnityWebRequestModule.dll", "UnityEngine.Networking", "UnityWebRequest", "get_url", 0);
    if (getUrl.methodPointer == nullptr || getUrl.methodInfo == nullptr) return false;
    unityGetUrl = reinterpret_cast<GetUrlMethod>(getUrl.methodPointer);
    unityGetUrlMethodInfo = getUrl.methodInfo;

    unityInternalSetUrl = reinterpret_cast<StringMethod>(il2cpp::FindMethod(
        "UnityEngine.UnityWebRequestModule.dll", "UnityEngine.Networking", "UnityWebRequest", "InternalSetUrl", 1));
    if (unityInternalSetUrl == nullptr) return false;

    unityBeginWebRequest = reinterpret_cast<BeginWebRequestMethod>(il2cpp::FindMethod(
        "UnityEngine.UnityWebRequestModule.dll", "UnityEngine.Networking", "UnityWebRequest", "BeginWebRequest", 0));
    if (unityBeginWebRequest == nullptr) return false;

    unitySendWebRequest = reinterpret_cast<SendWebRequestMethod>(il2cpp::FindMethod(
        "UnityEngine.UnityWebRequestModule.dll", "UnityEngine.Networking", "UnityWebRequest", "SendWebRequest", 0));
    if (unitySendWebRequest == nullptr) return false;

    browserLoadUrl = reinterpret_cast<BrowserLoadMethod>(il2cpp::FindMethod(
        "ZFBrowser.dll", "ZenFulcrum.EmbeddedBrowser", "Browser", "LoadURL", 2));
    return true;
}

bool AttachHooks()
{
    LONG status = DetourTransactionBegin();
    if (status != NO_ERROR) return false;
    detour_threads::UpdateScope threadUpdates;
    status = threadUpdates.EnlistAll();
    if (status == NO_ERROR) status = DetourAttach(reinterpret_cast<PVOID*>(&unitySetUrl), UnitySetUrlHook);
    if (status == NO_ERROR) status = DetourAttach(reinterpret_cast<PVOID*>(&unityInternalSetUrl), UnityInternalSetUrlHook);
    if (status == NO_ERROR) status = DetourAttach(reinterpret_cast<PVOID*>(&unityBeginWebRequest), BeginWebRequestHook);
    if (status == NO_ERROR) status = DetourAttach(reinterpret_cast<PVOID*>(&unitySendWebRequest), SendWebRequestHook);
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
}

namespace redirect
{
bool Install(const config::Settings& settings)
{
    redirectBase = Utf8ToWide(settings.redirectUrl);
    redirectHost = ExtractHost(redirectBase);
    if (redirectBase.empty() || redirectHost.empty())
    {
        logging::Write("redirect_url is not valid UTF-8 or has no host");
        return false;
    }
    whitelistDomains.clear();
    redirectDomains.clear();
    for (const auto& domain : settings.whitelistDomains) whitelistDomains.push_back(Lowercase(Utf8ToWide(domain)));
    for (const auto& domain : settings.redirectDomains) redirectDomains.push_back(Lowercase(Utf8ToWide(domain)));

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
}
