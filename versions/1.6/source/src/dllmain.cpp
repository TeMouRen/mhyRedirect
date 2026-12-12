#include "config.hpp"
#include "exports.hpp"
#include "il2cpp.hpp"
#include "log.hpp"
#include "redirect.hpp"
#include "win11_compat.hpp"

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
    logging::Write("Genshin 1.6 URL redirect worker started");
    logging::Write("Config loaded; redirect_url=%s", settings.redirectUrl.c_str());
    if (settings.win11Compatibility)
    {
        if (!win11_compat::Enable())
            logging::Write("Win11 compatibility could not be enabled; URL redirect initialization will continue");
    }
    else
    {
        logging::Write("parameters.win11_compatibility is false; compatibility hooks not loaded");
    }

    if (!settings.redirectHooks)
    {
        logging::Write("parameters.redirect_hooks is false; no hooks installed");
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
    if (!il2cpp::Initialize(userAssembly))
    {
        logging::Write("Failed to resolve required IL2CPP exports");
        return 0;
    }

    for (int attempt = 0; attempt < 240; ++attempt)
    {
        if (redirect::Install(settings))
        {
            logging::Write("Initialization complete");
            return 0;
        }
        if (attempt == 0 || (attempt + 1) % 20 == 0)
            logging::Write("IL2CPP methods not ready yet (attempt %d)", attempt + 1);
        Sleep(500);
    }
    logging::Write("Timed out resolving the two required URL methods");
    return 0;
}
}

BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, void*)
{
    if (reason != DLL_PROCESS_ATTACH) return TRUE;
    DisableThreadLibraryCalls(instance);
    if (!exports::Load()) return FALSE;
    HANDLE thread = CreateThread(nullptr, 0, WorkerThread, instance, 0, nullptr);
    if (thread != nullptr) CloseHandle(thread);
    return TRUE;
}
