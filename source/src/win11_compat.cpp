#include "win11_compat.hpp"

#include "log.hpp"

#include <Windows.h>
#include <MinHook.h>

#include <algorithm>
#include <cassert>
#include <memory>
#include <mutex>
#include <optional>
#include <unordered_map>
#include <vector>

#include "Backend.h"
#include "Common.h"
#include "EmulatorBackend.h"
#include "PacketCrypt.h"
#include "mhyprot2.h"

namespace
{
template <typename T>
MH_STATUS CreateHook(LPVOID target, LPVOID detour, T** original)
{
    return MH_CreateHook(target, detour, reinterpret_cast<LPVOID*>(original));
}

struct CompatibilityState
{
    std::unique_ptr<EmulatorBackend> backend;
    std::mutex initMutex;
    std::mutex ioctlMutex;
    std::mutex driverHandlesMutex;
    std::unordered_map<HANDLE, size_t> driverHandles;
    bool hooksInstalled = false;
};

CompatibilityState& State()
{
    static auto* state = new CompatibilityState();
    return *state;
}

const wchar_t* SafeWide(const wchar_t* value)
{
    return value != nullptr ? value : L"(null)";
}

void LogMinHookFailure(const char* stage, const char* name, MH_STATUS status)
{
    logging::Write(
        "Win11 compatibility %s %s failed: %s (%d)",
        stage,
        name,
        MH_StatusToString(status),
        static_cast<int>(status));
}

struct PendingHook
{
    const char* name;
    LPVOID target;
};

void RollBackHooks(const std::vector<PendingHook>& hooks)
{
    MH_DisableHook(MH_ALL_HOOKS);
    for (auto it = hooks.rbegin(); it != hooks.rend(); ++it) MH_RemoveHook(it->target);
    MH_Uninitialize();
}

template <typename T>
bool CreatePendingHook(
    const char* name,
    LPVOID target,
    LPVOID detour,
    T** original,
    std::vector<PendingHook>& hooks)
{
    const MH_STATUS status = CreateHook(target, detour, original);
    if (status != MH_OK)
    {
        LogMinHookFailure("create hook for", name, status);
        return false;
    }
    hooks.push_back({ name, target });
    return true;
}

bool IsDriverHandle(HANDLE handle)
{
    const std::lock_guard lock(State().driverHandlesMutex);
    return State().driverHandles.contains(handle);
}

void TrackDriverHandle(HANDLE handle)
{
    const std::lock_guard lock(State().driverHandlesMutex);
    ++State().driverHandles[handle];
}

bool UntrackDriverHandle(HANDLE handle)
{
    const std::lock_guard lock(State().driverHandlesMutex);
    const auto it = State().driverHandles.find(handle);
    if (it == State().driverHandles.end()) return false;
    if (--it->second == 0) State().driverHandles.erase(it);
    return true;
}

using DeviceIoControlFn = BOOL(WINAPI*)(HANDLE, DWORD, LPVOID, DWORD, LPVOID, DWORD, LPDWORD, LPOVERLAPPED);
using TerminateProcessFn = BOOL(WINAPI*)(HANDLE, UINT);
using CompareObjectHandlesFn = BOOL(WINAPI*)(HANDLE, HANDLE);
using CreateServiceWFn = SC_HANDLE(WINAPI*)(SC_HANDLE, LPCWSTR, LPCWSTR, DWORD, DWORD, DWORD, DWORD, LPCWSTR, LPCWSTR, LPDWORD, LPCWSTR, LPCWSTR, LPCWSTR);
using OpenServiceWFn = SC_HANDLE(WINAPI*)(SC_HANDLE, LPCWSTR, DWORD);
using StartServiceWFn = BOOL(WINAPI*)(SC_HANDLE, DWORD, const wchar_t**);
using QueryServiceStatusFn = BOOL(WINAPI*)(SC_HANDLE, LPSERVICE_STATUS);
using ControlServiceFn = BOOL(WINAPI*)(SC_HANDLE, DWORD, LPSERVICE_STATUS);
using DeleteServiceFn = BOOL(WINAPI*)(SC_HANDLE);
using CloseServiceHandleFn = BOOL(WINAPI*)(SC_HANDLE);
using OpenSCManagerWFn = SC_HANDLE(WINAPI*)(LPCWSTR, LPCWSTR, DWORD);
using CreateFileWFn = HANDLE(WINAPI*)(LPCWSTR, DWORD, DWORD, LPSECURITY_ATTRIBUTES, DWORD, DWORD, HANDLE);
using CloseHandleFn = BOOL(WINAPI*)(HANDLE);

DeviceIoControlFn orig_DeviceIoControl = DeviceIoControl;
TerminateProcessFn orig_TerminateProcess = nullptr;
CompareObjectHandlesFn compare_ObjectHandles = nullptr;
CreateServiceWFn orig_CreateServiceW = CreateServiceW;
OpenServiceWFn orig_OpenServiceW = OpenServiceW;
StartServiceWFn orig_StartServiceW = StartServiceW;
QueryServiceStatusFn orig_QueryServiceStatus = QueryServiceStatus;
ControlServiceFn orig_ControlService = ControlService;
DeleteServiceFn orig_DeleteService = DeleteService;
CloseServiceHandleFn orig_CloseServiceHandle = CloseServiceHandle;
OpenSCManagerWFn orig_OpenSCManagerW = OpenSCManagerW;
CreateFileWFn orig_CreateFileW = CreateFileW;
CloseHandleFn orig_CloseHandle = CloseHandle;

BOOL WINAPI custom_DeviceIoControl(
    HANDLE hDevice,
    DWORD dwIoControlCode,
    LPVOID lpInBuffer,
    DWORD nInBufferSize,
    LPVOID lpOutBuffer,
    DWORD nOutBufferSize,
    LPDWORD lpBytesReturned,
    LPOVERLAPPED lpOverlapped)
{
    const std::lock_guard<std::mutex> lock(State().ioctlMutex);
    const bool isDriver = IsDriverHandle(hDevice);
    std::optional<BOOL> hookRet;
    std::optional<std::vector<uint8_t>> customOutput;

    if (isDriver)
    {
        logging::Write(
            "[Win11 compat] IOCTL %s (0x%08lX) in=%lu out=%lu",
            IoctlToString(dwIoControlCode),
            static_cast<unsigned long>(dwIoControlCode),
            static_cast<unsigned long>(nInBufferSize),
            static_cast<unsigned long>(nOutBufferSize));

        if (lpBytesReturned == nullptr)
        {
            SetLastError(ERROR_INVALID_PARAMETER);
            return FALSE;
        }

        if (dwIoControlCode == static_cast<DWORD>(MhyProt2Ioctl::DrvInit))
        {
            assert(nInBufferSize == 0x10);
            customOutput = State().backend->DriverInit(lpInBuffer);
            if (customOutput.has_value()) hookRet = TRUE;
        }
        else
        {
            assert(nInBufferSize >= sizeof(uint64_t));
            auto input = PacketCrypt::Decrypt(lpInBuffer, nInBufferSize);
            customOutput = State().backend->HandleIOCTLRequest(dwIoControlCode, std::move(input));
            if (customOutput.has_value()) hookRet = TRUE;
        }
    }

    const BOOL ret = hookRet.has_value()
        ? hookRet.value()
        : orig_DeviceIoControl(
            hDevice,
            dwIoControlCode,
            lpInBuffer,
            nInBufferSize,
            lpOutBuffer,
            nOutBufferSize,
            lpBytesReturned,
            lpOverlapped);

    if (customOutput.has_value())
    {
        const auto& output = customOutput.value();
        const DWORD returned = static_cast<DWORD>(std::min<size_t>(output.size(), nOutBufferSize));
        *lpBytesReturned = returned;
        if (returned != 0 && lpOutBuffer != nullptr) memcpy(lpOutBuffer, output.data(), returned);
        logging::Write(
            "[Win11 compat] IOCTL %s produced %lu bytes",
            IoctlToString(dwIoControlCode),
            static_cast<unsigned long>(returned));
    }

    if (isDriver)
    {
        if (dwIoControlCode != static_cast<DWORD>(MhyProt2Ioctl::DrvInit))
        {
            auto input = PacketCrypt::Decrypt(lpInBuffer, nInBufferSize);
            std::vector<uint8_t> encryptedOutput;
            if (customOutput.has_value())
            {
                encryptedOutput = customOutput.value();
            }
            else if (lpOutBuffer != nullptr && lpBytesReturned != nullptr && *lpBytesReturned != 0)
            {
                encryptedOutput.assign(
                    static_cast<uint8_t*>(lpOutBuffer),
                    static_cast<uint8_t*>(lpOutBuffer) + *lpBytesReturned);
            }

            if (!encryptedOutput.empty())
            {
                auto output = PacketCrypt::Decrypt(encryptedOutput.data(), encryptedOutput.size());
                State().backend->HandleIOCTLResponse(dwIoControlCode, std::move(input), std::move(output));
            }
        }
        else if (customOutput.has_value() && lpOutBuffer != nullptr && lpBytesReturned != nullptr)
        {
            Common::Hexdump(lpOutBuffer, *lpBytesReturned);
        }
    }

    return ret;
}

BOOL WINAPI custom_TerminateProcess(HANDLE hProcess, UINT uExitCode)
{
    const bool isPseudoHandle = hProcess == GetCurrentProcess();
    const DWORD processId = isPseudoHandle ? GetCurrentProcessId() : GetProcessId(hProcess);
    const bool isCurrentProcess = processId == GetCurrentProcessId()
        || (!isPseudoHandle && hProcess != nullptr && compare_ObjectHandles != nullptr
            && compare_ObjectHandles(hProcess, GetCurrentProcess()));
    if (!isCurrentProcess) return orig_TerminateProcess(hProcess, uExitCode);

    logging::Write(
        "[Win11 compat] blocked TerminateProcess for current process handle=%p exit_code=%u",
        hProcess,
        uExitCode);
    SetLastError(ERROR_ACCESS_DENIED);
    return FALSE;
}

SC_HANDLE WINAPI custom_CreateServiceW(
    SC_HANDLE hSCManager,
    LPCWSTR lpServiceName,
    LPCWSTR lpDisplayName,
    DWORD dwDesiredAccess,
    DWORD dwServiceType,
    DWORD dwStartType,
    DWORD dwErrorControl,
    LPCWSTR lpBinaryPathName,
    LPCWSTR lpLoadOrderGroup,
    LPDWORD lpdwTagId,
    LPCWSTR lpDependencies,
    LPCWSTR lpServiceStartName,
    LPCWSTR lpPassword)
{
    const auto hookRet = State().backend->CreateServiceWHook(lpServiceName);
    const SC_HANDLE ret = hookRet.has_value()
        ? hookRet.value()
        : orig_CreateServiceW(
            hSCManager,
            lpServiceName,
            lpDisplayName,
            dwDesiredAccess,
            dwServiceType,
            dwStartType,
            dwErrorControl,
            lpBinaryPathName,
            lpLoadOrderGroup,
            lpdwTagId,
            lpDependencies,
            lpServiceStartName,
            lpPassword);
    logging::Write("[Win11 compat] CreateServiceW %ls -> %p", SafeWide(lpServiceName), ret);
    return ret;
}

SC_HANDLE WINAPI custom_OpenServiceW(SC_HANDLE hSCManager, LPCWSTR lpServiceName, DWORD dwDesiredAccess)
{
    const auto hookRet = State().backend->OpenServiceWHook(lpServiceName);
    const SC_HANDLE ret = hookRet.has_value()
        ? hookRet.value()
        : orig_OpenServiceW(hSCManager, lpServiceName, dwDesiredAccess);
    logging::Write("[Win11 compat] OpenServiceW %ls -> %p", SafeWide(lpServiceName), ret);
    return ret;
}

BOOL WINAPI custom_StartServiceW(SC_HANDLE hService, DWORD dwNumServiceArgs, const wchar_t** lpServiceArgVectors)
{
    const auto hookRet = State().backend->StartServiceWHook(hService);
    const BOOL ret = hookRet.has_value()
        ? hookRet.value()
        : orig_StartServiceW(hService, dwNumServiceArgs, lpServiceArgVectors);
    logging::Write("[Win11 compat] StartServiceW handle=%p -> %s", hService, ret ? "true" : "false");
    return ret;
}

BOOL WINAPI custom_QueryServiceStatus(SC_HANDLE hService, LPSERVICE_STATUS lpServiceStatus)
{
    const BOOL ret = orig_QueryServiceStatus(hService, lpServiceStatus);
    logging::Write(
        "[Win11 compat] QueryServiceStatus handle=%p -> %s state=0x%08lX",
        hService,
        ret ? "true" : "false",
        ret && lpServiceStatus != nullptr ? static_cast<unsigned long>(lpServiceStatus->dwCurrentState) : 0UL);
    return ret;
}

BOOL WINAPI custom_ControlService(SC_HANDLE hService, DWORD dwControl, LPSERVICE_STATUS lpServiceStatus)
{
    const auto hookRet = State().backend->ControlServiceHook(hService, dwControl, lpServiceStatus);
    const BOOL ret = hookRet.has_value()
        ? hookRet.value()
        : orig_ControlService(hService, dwControl, lpServiceStatus);
    logging::Write(
        "[Win11 compat] ControlService handle=%p control=0x%08lX -> %s",
        hService,
        static_cast<unsigned long>(dwControl),
        ret ? "true" : "false");
    return ret;
}

BOOL WINAPI custom_DeleteService(SC_HANDLE hService)
{
    const auto hookRet = State().backend->DeleteServiceHook(hService);
    const BOOL ret = hookRet.has_value() ? hookRet.value() : orig_DeleteService(hService);
    logging::Write("[Win11 compat] DeleteService handle=%p -> %s", hService, ret ? "true" : "false");
    return ret;
}

BOOL WINAPI custom_CloseServiceHandle(SC_HANDLE hService)
{
    const auto hookRet = State().backend->CloseServiceHandleHook(hService);
    const BOOL ret = hookRet.has_value() ? hookRet.value() : orig_CloseServiceHandle(hService);
    logging::Write("[Win11 compat] CloseServiceHandle handle=%p -> %s", hService, ret ? "true" : "false");
    return ret;
}

SC_HANDLE WINAPI custom_OpenSCManagerW(LPCWSTR lpMachineName, LPCWSTR lpDatabaseName, DWORD dwDesiredAccess)
{
    const auto hookRet = State().backend->OpenSCManagerWHook(lpMachineName, lpDatabaseName, dwDesiredAccess);
    const SC_HANDLE ret = hookRet.has_value()
        ? hookRet.value()
        : orig_OpenSCManagerW(lpMachineName, lpDatabaseName, dwDesiredAccess);
    logging::Write(
        "[Win11 compat] OpenSCManagerW machine=%ls database=%ls access=0x%08lX -> %p",
        SafeWide(lpMachineName),
        SafeWide(lpDatabaseName),
        static_cast<unsigned long>(dwDesiredAccess),
        ret);
    return ret;
}

HANDLE WINAPI custom_CreateFileW(
    LPCWSTR lpFileName,
    DWORD dwDesiredAccess,
    DWORD dwShareMode,
    LPSECURITY_ATTRIBUTES lpSecurityAttributes,
    DWORD dwCreationDisposition,
    DWORD dwFlagsAndAttributes,
    HANDLE hTemplateFile)
{
    const bool isDriver = lpFileName != nullptr && wcscmp(lpFileName, L"\\\\.\\mhyprot2") == 0;
    std::optional<HANDLE> hookRet;
    if (isDriver) hookRet = State().backend->OpenDriverPipe();

    const HANDLE ret = hookRet.has_value()
        ? hookRet.value()
        : orig_CreateFileW(
            lpFileName,
            dwDesiredAccess,
            dwShareMode,
            lpSecurityAttributes,
            dwCreationDisposition,
            dwFlagsAndAttributes,
            hTemplateFile);

    if (isDriver)
    {
        TrackDriverHandle(ret);
        logging::Write("[Win11 compat] CreateFileW opened mhyprot2 pipe -> %p", ret);
    }

    return ret;
}

BOOL WINAPI custom_CloseHandle(HANDLE handle)
{
    if (!UntrackDriverHandle(handle)) return orig_CloseHandle(handle);
    logging::Write("[Win11 compat] CloseHandle closed mhyprot2 pipe -> %p", handle);
    return TRUE;
}

bool InstallHooks()
{
    const MH_STATUS initStatus = MH_Initialize();
    if (initStatus != MH_OK)
    {
        LogMinHookFailure("initialize", "MinHook", initStatus);
        return false;
    }

    HMODULE kernelBase = GetModuleHandleW(L"kernelbase.dll");
    if (kernelBase == nullptr)
    {
        logging::Write("Win11 compatibility failed to resolve kernelbase.dll");
        MH_Uninitialize();
        return false;
    }

    const FARPROC terminateProcessTarget = GetProcAddress(kernelBase, "TerminateProcess");
    if (terminateProcessTarget == nullptr)
    {
        logging::Write("Win11 compatibility failed to resolve kernelbase!TerminateProcess");
        MH_Uninitialize();
        return false;
    }
    compare_ObjectHandles = reinterpret_cast<CompareObjectHandlesFn>(GetProcAddress(kernelBase, "CompareObjectHandles"));
    if (compare_ObjectHandles == nullptr)
        logging::Write("Win11 compatibility could not resolve kernelbase!CompareObjectHandles; using PID-only termination guard");

    std::vector<PendingHook> hooks;
    hooks.reserve(12);
    const bool created =
        CreatePendingHook("DeviceIoControl", reinterpret_cast<LPVOID>(DeviceIoControl), reinterpret_cast<LPVOID>(&custom_DeviceIoControl), &orig_DeviceIoControl, hooks)
        && CreatePendingHook("TerminateProcess", reinterpret_cast<LPVOID>(terminateProcessTarget), reinterpret_cast<LPVOID>(&custom_TerminateProcess), &orig_TerminateProcess, hooks)
        && CreatePendingHook("CreateServiceW", reinterpret_cast<LPVOID>(CreateServiceW), reinterpret_cast<LPVOID>(&custom_CreateServiceW), &orig_CreateServiceW, hooks)
        && CreatePendingHook("OpenServiceW", reinterpret_cast<LPVOID>(OpenServiceW), reinterpret_cast<LPVOID>(&custom_OpenServiceW), &orig_OpenServiceW, hooks)
        && CreatePendingHook("StartServiceW", reinterpret_cast<LPVOID>(StartServiceW), reinterpret_cast<LPVOID>(&custom_StartServiceW), &orig_StartServiceW, hooks)
        && CreatePendingHook("QueryServiceStatus", reinterpret_cast<LPVOID>(QueryServiceStatus), reinterpret_cast<LPVOID>(&custom_QueryServiceStatus), &orig_QueryServiceStatus, hooks)
        && CreatePendingHook("ControlService", reinterpret_cast<LPVOID>(ControlService), reinterpret_cast<LPVOID>(&custom_ControlService), &orig_ControlService, hooks)
        && CreatePendingHook("DeleteService", reinterpret_cast<LPVOID>(DeleteService), reinterpret_cast<LPVOID>(&custom_DeleteService), &orig_DeleteService, hooks)
        && CreatePendingHook("CloseServiceHandle", reinterpret_cast<LPVOID>(CloseServiceHandle), reinterpret_cast<LPVOID>(&custom_CloseServiceHandle), &orig_CloseServiceHandle, hooks)
        && CreatePendingHook("OpenSCManagerW", reinterpret_cast<LPVOID>(OpenSCManagerW), reinterpret_cast<LPVOID>(&custom_OpenSCManagerW), &orig_OpenSCManagerW, hooks)
        && CreatePendingHook("CreateFileW", reinterpret_cast<LPVOID>(CreateFileW), reinterpret_cast<LPVOID>(&custom_CreateFileW), &orig_CreateFileW, hooks)
        && CreatePendingHook("CloseHandle", reinterpret_cast<LPVOID>(CloseHandle), reinterpret_cast<LPVOID>(&custom_CloseHandle), &orig_CloseHandle, hooks);

    if (!created)
    {
        RollBackHooks(hooks);
        return false;
    }

    for (const auto& hook : hooks)
    {
        const MH_STATUS queueStatus = MH_QueueEnableHook(hook.target);
        if (queueStatus != MH_OK)
        {
            LogMinHookFailure("queue hook for", hook.name, queueStatus);
            RollBackHooks(hooks);
            return false;
        }
    }

    const MH_STATUS applyStatus = MH_ApplyQueued();
    if (applyStatus != MH_OK)
    {
        LogMinHookFailure("apply queued hooks for", "Win11 compatibility", applyStatus);
        RollBackHooks(hooks);
        return false;
    }

    for (const auto& hook : hooks) logging::Write("Win11 compatibility installed hook for %s", hook.name);
    return true;
}
}

namespace win11_compat
{
bool Enable()
{
    std::lock_guard lock(State().initMutex);
    if (State().hooksInstalled) return true;

    logging::Write("Win11 compatibility upstream early init started");
    State().backend = std::make_unique<EmulatorBackend>();
    {
        const std::lock_guard handlesLock(State().driverHandlesMutex);
        State().driverHandles.clear();
    }

    if (!InstallHooks())
    {
        State().backend.reset();
        logging::Write("Win11 compatibility upstream early init failed");
        return false;
    }

    State().hooksInstalled = true;
    logging::Write("Win11 compatibility upstream hooks installed");
    return true;
}
}
