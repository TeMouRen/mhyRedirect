#include "rsa_patch.hpp"

#include "detour_threads.hpp"
#include "detours.h"
#include "il2cpp.hpp"
#include "log.hpp"
#include "rsa_keys.hpp"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <fstream>
#include <iterator>
#include <string>
#include <string_view>

namespace
{
constexpr size_t kMaximumKeySize = 8192;

using SdkRsaEncryptMethod = void* (__fastcall*)(il2cpp::ManagedString*, void*, const void*);
using RsaFromXmlStringMethod = void (__fastcall*)(void*, il2cpp::ManagedString*, const void*);

SdkRsaEncryptMethod originalSdkRsaEncrypt = nullptr;
RsaFromXmlStringMethod originalRsaFromXmlString = nullptr;
std::wstring authReplacementModulus;
std::wstring signingReplacementModulus;
std::atomic_bool installed = false;
bool patternFailureLogged = false;

std::string ReadReplacementKey(
    const std::filesystem::path& gameDirectory,
    const wchar_t* fileName,
    std::string_view defaultKey,
    const char* role)
{
    const auto path = gameDirectory / fileName;
    std::ifstream input(path, std::ios::binary);
    if (!input)
    {
        logging::Write("%ls not found; using embedded Grasscutter %s public key", fileName, role);
        return std::string(defaultKey);
    }

    std::string value((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
    if (value.size() >= 3
        && static_cast<unsigned char>(value[0]) == 0xEF
        && static_cast<unsigned char>(value[1]) == 0xBB
        && static_cast<unsigned char>(value[2]) == 0xBF)
        value.erase(0, 3);

    const auto isWhitespace = [](unsigned char c) { return std::isspace(c) != 0; };
    value.erase(value.begin(), std::find_if_not(value.begin(), value.end(), isWhitespace));
    value.erase(std::find_if_not(value.rbegin(), value.rend(), isWhitespace).base(), value.end());

    if (value.empty())
    {
        logging::Write("%ls is empty; using embedded Grasscutter %s public key", fileName, role);
        return std::string(defaultKey);
    }
    if (value.size() > kMaximumKeySize || !rsa_keys::IsPublicKeyXml(value))
    {
        logging::Write(
            "%ls is not a valid RSAKeyValue public key; using embedded Grasscutter %s public key",
            fileName,
            role);
        return std::string(defaultKey);
    }
    logging::Write("Using RSA %s public key from %ls (%zu bytes)", role, fileName, value.size());
    return value;
}

bool LoadReplacementModulus(
    const std::filesystem::path& gameDirectory,
    const wchar_t* fileName,
    std::string_view defaultKey,
    const char* role,
    std::wstring& output)
{
    const std::string xml = ReadReplacementKey(gameDirectory, fileName, defaultKey, role);
    std::string modulus;
    if (!rsa_keys::TryGetPublicModulus(xml, modulus)) return false;
    output.assign(modulus.begin(), modulus.end());
    return true;
}

il2cpp::ManagedString* RewriteManagedKey(il2cpp::ManagedString* publicKey, const char* hookName)
{
    if (publicKey == nullptr || publicKey->length <= 0
        || publicKey->length > static_cast<int32_t>(kMaximumKeySize))
        return publicKey;

    const std::wstring_view xml(publicKey->chars, static_cast<size_t>(publicKey->length));
    const rsa_keys::KeyRole role = rsa_keys::ClassifyOriginalKey(xml);
    if (role == rsa_keys::KeyRole::None) return publicKey;

    const std::wstring_view replacement = role == rsa_keys::KeyRole::Auth
        ? std::wstring_view(authReplacementModulus)
        : std::wstring_view(signingReplacementModulus);
    std::wstring rewritten;
    if (!rsa_keys::RewritePublicKey(xml, replacement, rewritten))
    {
        logging::Write("%s failed to rewrite the 2.8 %s public key", hookName, rsa_keys::RoleName(role));
        return publicKey;
    }
    if (auto* managed = il2cpp::NewString(rewritten))
    {
        logging::Write(
            "%s replaced the 2.8 %s public key modulus (%zu characters)",
            hookName,
            rsa_keys::RoleName(role),
            replacement.size());
        return managed;
    }
    logging::Write("%s failed to allocate the 2.8 %s public key", hookName, rsa_keys::RoleName(role));
    return publicKey;
}

void* __fastcall SdkRsaEncryptHook(il2cpp::ManagedString* publicKey, void* content, const void* method)
{
    return originalSdkRsaEncrypt(RewriteManagedKey(publicKey, "SDKUtil.RSAEncrypt"), content, method);
}

void __fastcall RsaFromXmlStringHook(void* instance, il2cpp::ManagedString* publicKey, const void* method)
{
    originalRsaFromXmlString(instance, RewriteManagedKey(publicKey, "RSA.FromXmlString"), method);
}
}

namespace rsa_patch
{
bool Install(HMODULE userAssembly, const std::filesystem::path& gameDirectory, const Options& options)
{
    if (installed.load()) return true;
    if (!options.hookSdkEncrypt && !options.hookFromXmlString)
    {
        logging::Write("RSA patch skipped because both rsa_sdk_encrypt and rsa_from_xml_string are disabled");
        installed.store(true);
        return true;
    }

    std::string imageName;
    unsigned char* sdkTarget = nullptr;
    if (options.hookSdkEncrypt)
    {
        sdkTarget = reinterpret_cast<unsigned char*>(il2cpp::FindUniqueMethodAnyImage(
            "MiHoYo.SDK", "SDKUtil", "RSAEncrypt", 2, imageName));
    }
    unsigned char* fromXmlTarget = nullptr;
    if (options.hookFromXmlString)
    {
        fromXmlTarget = reinterpret_cast<unsigned char*>(il2cpp::FindMethod(
            "mscorlib.dll", "System.Security.Cryptography", "RSA", "FromXmlString", 1));
    }
    const bool sdkReady = !options.hookSdkEncrypt || sdkTarget != nullptr;
    const bool fromXmlReady = !options.hookFromXmlString || fromXmlTarget != nullptr;
    if (!sdkReady || !fromXmlReady)
    {
        if (!patternFailureLogged)
        {
            logging::Write(
                "RSA targets are not ready; sdk=%s from_xml=%s; RSA patch will retry",
                options.hookSdkEncrypt ? (sdkTarget != nullptr ? "ready" : "waiting") : "disabled",
                options.hookFromXmlString ? (fromXmlTarget != nullptr ? "ready" : "waiting") : "disabled");
            patternFailureLogged = true;
        }
        return false;
    }
    if (!LoadReplacementModulus(
            gameDirectory,
            L"AuthPublicKey.txt",
            rsa_keys::DefaultAuthPublicKeyXml(),
            "auth",
            authReplacementModulus)
        || !LoadReplacementModulus(
            gameDirectory,
            L"PublicKey.txt",
            rsa_keys::DefaultSigningPublicKeyXml(),
            "signing",
            signingReplacementModulus))
    {
        logging::Write("Failed to initialize embedded RSA replacement keys");
        return false;
    }
    const auto moduleBase = reinterpret_cast<uintptr_t>(userAssembly);
    if (options.hookSdkEncrypt)
    {
        logging::Write(
            "Resolved MiHoYo.SDK.SDKUtil.RSAEncrypt in %s at %p (RVA 0x%llX)",
            imageName.c_str(),
            sdkTarget,
            static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(sdkTarget) - moduleBase));
    }
    else
    {
        logging::Write("RSA hook SDKUtil.RSAEncrypt disabled by config");
    }
    if (options.hookFromXmlString)
    {
        logging::Write(
            "Resolved System.Security.Cryptography.RSA.FromXmlString in mscorlib.dll at %p",
            fromXmlTarget);
    }
    else
    {
        logging::Write("RSA hook RSA.FromXmlString disabled by config");
    }
    originalSdkRsaEncrypt = reinterpret_cast<SdkRsaEncryptMethod>(sdkTarget);
    originalRsaFromXmlString = reinterpret_cast<RsaFromXmlStringMethod>(fromXmlTarget);

    LONG status = DetourTransactionBegin();
    if (status != NO_ERROR)
    {
        logging::Write("RSA detour transaction failed to begin with status %ld", status);
        return false;
    }
    detour_threads::UpdateScope threadUpdates;
    status = threadUpdates.EnlistAll();
    if (status == NO_ERROR && options.hookSdkEncrypt && originalSdkRsaEncrypt != nullptr)
        status = DetourAttach(reinterpret_cast<PVOID*>(&originalSdkRsaEncrypt), SdkRsaEncryptHook);
    if (status == NO_ERROR && options.hookFromXmlString && originalRsaFromXmlString != nullptr)
        status = DetourAttach(reinterpret_cast<PVOID*>(&originalRsaFromXmlString), RsaFromXmlStringHook);
    if (status != NO_ERROR)
    {
        DetourTransactionAbort();
        logging::Write("RSA detour attach failed with status %ld", status);
        originalSdkRsaEncrypt = nullptr;
        originalRsaFromXmlString = nullptr;
        return false;
    }
    status = DetourTransactionCommit();
    if (status != NO_ERROR)
    {
        logging::Write("RSA detour commit failed with status %ld", status);
        originalSdkRsaEncrypt = nullptr;
        originalRsaFromXmlString = nullptr;
        return false;
    }

    installed.store(true);
    logging::Write(
        "2.8 RSA public-key hooks installed; sdk=%s from_xml=%s",
        options.hookSdkEncrypt ? "installed" : "disabled",
        options.hookFromXmlString ? "installed" : "disabled");
    return true;
}
}
