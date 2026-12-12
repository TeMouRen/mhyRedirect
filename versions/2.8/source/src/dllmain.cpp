#include "config.hpp"
#include "exports.hpp"
#include "il2cpp.hpp"
#include "log.hpp"
#include "redirect.hpp"
#include "rsa_patch.hpp"
#include "win11_compat.hpp"

#include <Windows.h>
#include <filesystem>
#include <optional>
#include <string>

namespace
{
std::filesystem::path ModuleDirectory(HMODULE module)
{
    std::wstring path(32768, L'\0');
    const DWORD length = GetModuleFileNameW(module, path.data(), static_cast<DWORD>(path.size()));
    if (length == 0 || length >= path.size()) return std::filesystem::current_path();
    path.resize(length);
    return std::filesystem::path(path).parent_path();
}

DWORD WINAPI WorkerThread(void* parameter)
{
    const auto directory = ModuleDirectory(static_cast<HMODULE>(parameter));
    logging::Initialize(directory);

    config::Settings settings;
    std::string error;
    if (!config::Load(directory / L"config.json", settings, error))
    {
        logging::Write("Config error: %s", error.c_str());
        return 0;
    }

    logging::EnableFile(settings.saveLog);
    logging::EnableConsole(settings.enableConsole);
    logging::Write("Genshin 2.8 combined redirect worker started");
    logging::Write("Combined early init already completed in DllMain");
    logging::Write("Config loaded; redirect_url=%s", settings.redirectUrl.c_str());
    logging::Write(
        "Config flags; win11_compatibility=%s rsa_global=%s sdk_encrypt=%s from_xml=%s delay_ms=%lu",
        settings.win11Compatibility ? "true" : "false",
        settings.rsaKeyPatch ? "true" : "false",
        settings.rsaSdkEncrypt ? "true" : "false",
        settings.rsaFromXmlString ? "true" : "false",
        static_cast<unsigned long>(settings.rsaInstallDelayMs));

    if (!settings.redirectHooks && !settings.rsaKeyPatch)
    {
        logging::Write("parameters.redirect_hooks and parameters.rsa_key_patch are false; no hooks installed");
        return 0;
    }

    HMODULE userAssembly = nullptr;
    for (int attempt = 0; attempt < 240 && userAssembly == nullptr; ++attempt)
    {
        userAssembly = GetModuleHandleW(L"UserAssembly.dll");
        if (userAssembly == nullptr) Sleep(500);
    }
    if (userAssembly == nullptr)
    {
        logging::Write("Timed out waiting for UserAssembly.dll");
        return 0;
    }
    logging::Write("UserAssembly.dll loaded at %p", userAssembly);

    const bool anyRsaHookEnabled = settings.AnyRsaHookEnabled();
    const rsa_patch::Options rsaOptions {
        settings.rsaSdkEncrypt,
        settings.rsaFromXmlString
    };
    bool rsaInstalled = !anyRsaHookEnabled;
    bool redirectInstalled = !settings.redirectHooks;
    bool il2cppReady = false;
    std::optional<ULONGLONG> rsaReadyAt;
    if (!settings.rsaKeyPatch) logging::Write("parameters.rsa_key_patch is false; RSA hook not loaded");
    else if (!settings.rsaSdkEncrypt && !settings.rsaFromXmlString)
        logging::Write("parameters.rsa_key_patch is true but both RSA sub-hooks are disabled; RSA hook not loaded");
    if (!settings.redirectHooks) logging::Write("parameters.redirect_hooks is false; URL hooks not loaded");

    for (int attempt = 0; attempt < 240 && (!rsaInstalled || !redirectInstalled); ++attempt)
    {
        if (!il2cppReady)
        {
            il2cppReady = il2cpp::Initialize(userAssembly);
            if (il2cppReady)
            {
                rsaReadyAt = GetTickCount64() + settings.rsaInstallDelayMs;
                logging::Write(
                    "IL2CPP initialized; RSA delay countdown started (%lu ms)",
                    static_cast<unsigned long>(settings.rsaInstallDelayMs));
            }
        }

        if (il2cppReady && !rsaInstalled)
        {
            const ULONGLONG now = GetTickCount64();
            if (rsaReadyAt.has_value() && now >= *rsaReadyAt)
            {
                rsaInstalled = rsa_patch::Install(userAssembly, directory, rsaOptions);
            }
            else if (attempt == 0 || (attempt + 1) % 20 == 0)
            {
                logging::Write(
                    "RSA install delayed; waiting %llums more before attaching hooks",
                    static_cast<unsigned long long>(*rsaReadyAt - now));
            }
        }

        if (il2cppReady && !redirectInstalled && attempt >= 4)
        {
            redirectInstalled = redirect::Install(settings);
        }

        if (rsaInstalled && redirectInstalled) break;
        if (attempt == 0 || (attempt + 1) % 20 == 0)
        {
            logging::Write(
                "Hooks not ready yet (attempt %d, rsa=%s, redirect=%s)",
                attempt + 1,
                rsaInstalled ? "ready" : "waiting",
                redirectInstalled ? "ready" : "waiting");
        }
        Sleep(500);
    }

    if (!rsaInstalled && anyRsaHookEnabled) logging::Write("Timed out preparing the configured RSA hooks");
    if (!redirectInstalled && settings.redirectHooks) logging::Write("Timed out resolving the required URL methods");
    logging::Write(
        "Initialization complete; rsa=%s redirect=%s",
        anyRsaHookEnabled ? (rsaInstalled ? "installed" : "failed") : "disabled",
        settings.redirectHooks ? (redirectInstalled ? "installed" : "failed") : "disabled");
    return 0;
}
}

BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, void*)
{
    if (reason != DLL_PROCESS_ATTACH) return TRUE;

    DisableThreadLibraryCalls(instance);

    const auto directory = ModuleDirectory(instance);
    logging::Initialize(directory);
    logging::Write("Combined build early init started");

    config::Settings earlySettings;
    std::string configError;
    if (!config::Load(directory / L"config.json", earlySettings, configError))
    {
        logging::Write("Combined build early config error: %s", configError.c_str());
        return FALSE;
    }

    if (!exports::Load())
    {
        logging::Write("Combined build failed to load proxy exports");
        return FALSE;
    }

    if (earlySettings.win11Compatibility)
    {
        logging::Write("Combined build enabling integrated Win11 compatibility hooks");
        if (!win11_compat::Enable())
        {
            logging::Write("Combined build early Win11 compatibility init failed");
            return FALSE;
        }
    }
    else
    {
        logging::Write("parameters.win11_compatibility is false; compatibility hooks not loaded");
    }
    logging::Write("Combined build early init complete");

    HANDLE thread = CreateThread(nullptr, 0, WorkerThread, instance, 0, nullptr);
    if (thread != nullptr) CloseHandle(thread);
    return TRUE;
}
