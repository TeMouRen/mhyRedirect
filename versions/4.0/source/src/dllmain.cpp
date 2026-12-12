#include "config.hpp"
#include "early_guard.hpp"
#include "exports.hpp"
#include "il2cpp.hpp"
#include "log.hpp"
#include "redirect.hpp"
#include "rsa_patch.hpp"

#include <Windows.h>
#include <filesystem>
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

bool HasUnityWindow()
{
    struct State
    {
        DWORD processId;
        bool found;
    } state { GetCurrentProcessId(), false };

    EnumWindows([](HWND window, LPARAM parameter) -> BOOL {
        auto& current = *reinterpret_cast<State*>(parameter);
        DWORD processId = 0;
        GetWindowThreadProcessId(window, &processId);
        if (processId != current.processId) return TRUE;
        wchar_t className[64] = {};
        if (GetClassNameW(window, className, static_cast<int>(std::size(className))) > 0
            && wcscmp(className, L"UnityWndClass") == 0)
        {
            current.found = true;
            return FALSE;
        }
        return TRUE;
    }, reinterpret_cast<LPARAM>(&state));
    return state.found;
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
    logging::Write("Genshin 4.0 proxy-free patch started");
    logging::Write("Config loaded; redirect_url=%s", settings.redirectUrl.c_str());
    logging::Write(
        "Config flags; redirect_hooks=%s rsa_key_patch=%s",
        settings.redirectHooks ? "true" : "false",
        settings.rsaKeyPatch ? "true" : "false");
    logging::Write("Early report-module locks acquired: %zu", early_guard::LockedModuleCount());

    if (!settings.redirectHooks && !settings.rsaKeyPatch)
    {
        logging::Write("Both hook groups are disabled; initialization complete");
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

    if (settings.rsaKeyPatch)
    {
        bool windowReady = false;
        for (int attempt = 0; attempt < 240 && !windowReady; ++attempt)
        {
            windowReady = HasUnityWindow();
            if (!windowReady) Sleep(500);
        }
        if (!windowReady) logging::Write("Unity window was not observed; attempting RSA hook anyway");
    }

    const bool rsaInstalled = !settings.rsaKeyPatch || rsa_patch::Install(userAssembly, directory);
    if (!settings.rsaKeyPatch) logging::Write("parameters.rsa_key_patch is false; RSA hook not loaded");

    bool redirectInstalled = !settings.redirectHooks;
    bool nativeFallbackInstalled = false;
    bool il2cppReady = false;
    bool il2cppDiagnosticOnly = false;
    for (int attempt = 0; attempt < 240 && !redirectInstalled && !il2cppDiagnosticOnly; ++attempt)
    {
        if (!il2cppReady)
        {
            const il2cpp::InitializeState state = il2cpp::Initialize(userAssembly);
            il2cppReady = state == il2cpp::InitializeState::Ready;
            il2cppDiagnosticOnly = state == il2cpp::InitializeState::DiagnosticOnly;
        }
        if (il2cppReady) redirectInstalled = redirect::Install(settings);
        if (!redirectInstalled && !il2cppDiagnosticOnly)
        {
            if (attempt == 0 || (attempt + 1) % 20 == 0)
                logging::Write("URL hooks not ready yet (attempt %d)", attempt + 1);
            Sleep(500);
        }
    }
    if (!settings.redirectHooks) logging::Write("parameters.redirect_hooks is false; URL hooks not loaded");
    if (il2cppDiagnosticOnly)
    {
        logging::Write("Hidden IL2CPP API table is in diagnostic-only mode; installing native redirect fallback");
        nativeFallbackInstalled = redirect::InstallNativeFallback(settings);
        redirectInstalled = nativeFallbackInstalled;
        if (!nativeFallbackInstalled)
            logging::Write("Native redirect fallback install failed; redirect hooks remain unavailable in diagnostic-only mode");
    }

    logging::Write(
        "Initialization complete; rsa=%s redirect=%s",
        settings.rsaKeyPatch ? (rsaInstalled ? "installed" : "failed") : "disabled",
        settings.redirectHooks ? (redirectInstalled ? (nativeFallbackInstalled ? "native-fallback" : "installed") : (il2cppDiagnosticOnly ? "diagnostic-only" : "failed")) : "disabled");
    return 0;
}
}

BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, void*)
{
    if (reason != DLL_PROCESS_ATTACH) return TRUE;
    DisableThreadLibraryCalls(instance);
    early_guard::AcquireReportModuleLocks();
    if (!exports::Load()) return FALSE;
    HANDLE thread = CreateThread(nullptr, 0, WorkerThread, instance, 0, nullptr);
    if (thread != nullptr) CloseHandle(thread);
    return TRUE;
}