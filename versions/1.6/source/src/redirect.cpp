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
using BrowserLoadMethod = void (*)(void*, il2cpp::ManagedString*, bool, const void*);

StringMethod unitySetUrl = nullptr;
StringMethod uriConstructor = nullptr;
BrowserLoadMethod browserLoadUrl = nullptr;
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

il2cpp::ManagedString* RedirectString(il2cpp::ManagedString* value)
{
    if (value == nullptr || value->length <= 0 || value->length > 32768) return value;
    const std::wstring_view original(value->chars, static_cast<size_t>(value->length));
    if (!StartsWithHttp(original)) return value;
    const std::wstring host = ExtractHost(original);
    if (host.empty() || host == redirectHost || MatchesAny(host, whitelistDomains)) return value;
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
        logging::Write("Redirected request #%llu from host %ls to %ls", static_cast<unsigned long long>(count), host.c_str(), redirectHost.c_str());
        return managed;
    }
    logging::Write("Failed to allocate replacement URL string");
    return value;
}

void UnitySetUrlHook(void* instance, il2cpp::ManagedString* value, const void* method)
{
    unitySetUrl(instance, RedirectString(value), method);
}

void UriConstructorHook(void* instance, il2cpp::ManagedString* value, const void* method)
{
    uriConstructor(instance, RedirectString(value), method);
}

void BrowserLoadUrlHook(void* instance, il2cpp::ManagedString* value, bool force, const void* method)
{
    browserLoadUrl(instance, RedirectString(value), force, method);
}

bool ResolveTargets()
{
    unitySetUrl = reinterpret_cast<StringMethod>(il2cpp::FindMethod(
        "UnityEngine.UnityWebRequestModule.dll", "UnityEngine.Networking", "UnityWebRequest", "set_url", 1));
    uriConstructor = reinterpret_cast<StringMethod>(il2cpp::FindMethod(
        "System.dll", "System", "Uri", ".ctor", 1));
    browserLoadUrl = reinterpret_cast<BrowserLoadMethod>(il2cpp::FindMethod(
        "ZFBrowser.dll", "ZenFulcrum.EmbeddedBrowser", "Browser", "LoadURL", 2));
    return unitySetUrl != nullptr && uriConstructor != nullptr;
}

bool AttachHooks()
{
    LONG status = DetourTransactionBegin();
    if (status != NO_ERROR) return false;
    detour_threads::UpdateScope threadUpdates;
    status = threadUpdates.EnlistAll();
    if (status == NO_ERROR) status = DetourAttach(reinterpret_cast<PVOID*>(&unitySetUrl), UnitySetUrlHook);
    if (status == NO_ERROR) status = DetourAttach(reinterpret_cast<PVOID*>(&uriConstructor), UriConstructorHook);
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

    if (!ResolveTargets()) return false;
    logging::Write("Resolved UnityWebRequest.set_url at %p", unitySetUrl);
    logging::Write("Resolved System.Uri..ctor at %p", uriConstructor);
    if (browserLoadUrl != nullptr) logging::Write("Resolved Browser.LoadURL at %p", browserLoadUrl);
    else logging::Write("Browser.LoadURL not found; continuing with the two core hooks");

    if (!AttachHooks()) return false;
    logging::Write("URL redirect hooks installed; target=%s", settings.redirectUrl.c_str());
    return true;
}
}
