#include "win11_compat.hpp"

#include <Windows.h>

#include "detours.h"
#include "detour_threads.hpp"
#include "log.hpp"
#include "win11_compat/EmulatorBackend.h"
#include "win11_compat/PacketCrypt.h"
#include "win11_compat/mhyprot2.h"

#include <cstring>
#include <memory>
#include <mutex>
#include <optional>
#include <unordered_set>
#include <vector>

namespace
{
struct CompatibilityState
{
    std::unique_ptr<EmulatorBackend> backend;
    std::mutex installMutex;
    std::mutex ioctlMutex;
    std::mutex driverHandlesMutex;
    std::unordered_set<HANDLE> driverHandles;
    std::mutex managerHandlesMutex;
    std::unordered_set<SC_HANDLE> managerHandles;
    bool hooksInstalled = false;
};

CompatibilityState& State()
{
    static CompatibilityState* state = new CompatibilityState();
    return *state;
}

decltype(&DeviceIoControl) originalDeviceIoControl = DeviceIoControl;
decltype(&CreateServiceW) originalCreateServiceW = CreateServiceW;
decltype(&OpenServiceW) originalOpenServiceW = OpenServiceW;
decltype(&StartServiceW) originalStartServiceW = StartServiceW;
decltype(&QueryServiceStatus) originalQueryServiceStatus = QueryServiceStatus;
decltype(&ControlService) originalControlService = ControlService;
decltype(&DeleteService) originalDeleteService = DeleteService;
decltype(&CloseServiceHandle) originalCloseServiceHandle = CloseServiceHandle;
decltype(&OpenSCManagerW) originalOpenSCManagerW = OpenSCManagerW;
decltype(&CreateFileW) originalCreateFileW = CreateFileW;
decltype(&CloseHandle) originalCloseHandle = CloseHandle;

bool IsDriverHandle(HANDLE handle)
{
    std::lock_guard lock(State().driverHandlesMutex);
    return State().driverHandles.contains(handle);
}

void TrackDriverHandle(HANDLE handle)
{
    std::lock_guard lock(State().driverHandlesMutex);
    State().driverHandles.insert(handle);
}

bool UntrackDriverHandle(HANDLE handle)
{
    std::lock_guard lock(State().driverHandlesMutex);
    return State().driverHandles.erase(handle) != 0;
}

bool IsManagerHandle(SC_HANDLE handle)
{
    std::lock_guard lock(State().managerHandlesMutex);
    return State().managerHandles.contains(handle);
}

void TrackManagerHandle(SC_HANDLE handle)
{
    std::lock_guard lock(State().managerHandlesMutex);
    State().managerHandles.insert(handle);
}

void UntrackManagerHandle(SC_HANDLE handle)
{
    std::lock_guard lock(State().managerHandlesMutex);
    State().managerHandles.erase(handle);
}
BOOL WINAPI DeviceIoControlHook(
    HANDLE device,
    DWORD controlCode,
    void* inputBuffer,
    DWORD inputSize,
    void* outputBuffer,
    DWORD outputSize,
    DWORD* bytesReturned,
    OVERLAPPED* overlapped)
{
    if (!IsDriverHandle(device))
        return originalDeviceIoControl(
            device, controlCode, inputBuffer, inputSize, outputBuffer, outputSize, bytesReturned, overlapped);

    std::lock_guard lock(State().ioctlMutex);
    if (!IsDriverHandle(device))
    {
        SetLastError(ERROR_INVALID_HANDLE);
        return FALSE;
    }
    if (State().backend == nullptr || inputBuffer == nullptr || outputBuffer == nullptr || bytesReturned == nullptr)
    {
        SetLastError(ERROR_INVALID_PARAMETER);
        return FALSE;
    }
    *bytesReturned = 0;

    std::optional<std::vector<uint8_t>> customOutput;
    std::vector<uint8_t> decryptedInput;
    if (controlCode == static_cast<DWORD>(MhyProt2Ioctl::DrvInit))
    {
        if (inputSize != 0x10)
        {
            SetLastError(ERROR_INVALID_DATA);
            return FALSE;
        }
        customOutput = State().backend->DriverInit(inputBuffer);
    }
    else
    {
        if (inputSize < sizeof(uint64_t) || !PacketCrypt::IsInitialized())
        {
            SetLastError(ERROR_INVALID_DATA);
            return FALSE;
        }
        decryptedInput = PacketCrypt::Decrypt(inputBuffer, inputSize);
        customOutput = State().backend->HandleIOCTLRequest(controlCode, decryptedInput);
    }

    if (!customOutput.has_value())
    {
        SetLastError(ERROR_INVALID_DATA);
        return FALSE;
    }
    if (customOutput->size() > outputSize)
    {
        SetLastError(ERROR_INSUFFICIENT_BUFFER);
        return FALSE;
    }

    if (!customOutput->empty())
        memcpy(outputBuffer, customOutput->data(), customOutput->size());
    *bytesReturned = static_cast<DWORD>(customOutput->size());

    if (controlCode != static_cast<DWORD>(MhyProt2Ioctl::DrvInit))
    {
        auto decryptedOutput = PacketCrypt::Decrypt(customOutput->data(), customOutput->size());
        State().backend->HandleIOCTLResponse(controlCode, std::move(decryptedInput), std::move(decryptedOutput));
    }
    return TRUE;
}

SC_HANDLE WINAPI CreateServiceWHook(
    SC_HANDLE manager,
    const wchar_t* serviceName,
    const wchar_t* displayName,
    DWORD desiredAccess,
    DWORD serviceType,
    DWORD startType,
    DWORD errorControl,
    const wchar_t* binaryPath,
    const wchar_t* loadOrderGroup,
    DWORD* tagId,
    const wchar_t* dependencies,
    const wchar_t* serviceStartName,
    const wchar_t* password)
{
    if (!IsManagerHandle(manager)) return originalCreateServiceW(
        manager, serviceName, displayName, desiredAccess, serviceType, startType, errorControl,
        binaryPath, loadOrderGroup, tagId, dependencies, serviceStartName, password);
    if (const auto result = State().backend->CreateServiceWHook(manager, serviceName, desiredAccess); result.has_value())
        return result.value();
    return originalCreateServiceW(
        manager, serviceName, displayName, desiredAccess, serviceType, startType, errorControl,
        binaryPath, loadOrderGroup, tagId, dependencies, serviceStartName, password);
}

SC_HANDLE WINAPI OpenServiceWHook(SC_HANDLE manager, const wchar_t* serviceName, DWORD desiredAccess)
{
    if (!IsManagerHandle(manager)) return originalOpenServiceW(manager, serviceName, desiredAccess);
    if (const auto result = State().backend->OpenServiceWHook(manager, serviceName, desiredAccess); result.has_value())
        return result.value();
    return originalOpenServiceW(manager, serviceName, desiredAccess);
}

BOOL WINAPI StartServiceWHook(SC_HANDLE service, DWORD argumentCount, const wchar_t** arguments)
{
    if (const auto result = State().backend->StartServiceWHook(service); result.has_value())
        return result.value();
    return originalStartServiceW(service, argumentCount, arguments);
}

BOOL WINAPI QueryServiceStatusHook(SC_HANDLE service, SERVICE_STATUS* status)
{
    if (const auto result = State().backend->QueryServiceStatusHook(service, status); result.has_value())
        return result.value();
    return originalQueryServiceStatus(service, status);
}
BOOL WINAPI ControlServiceHook(SC_HANDLE service, DWORD control, SERVICE_STATUS* status)
{
    if (const auto result = State().backend->ControlServiceHook(service, control, status); result.has_value())
        return result.value();
    return originalControlService(service, control, status);
}

BOOL WINAPI DeleteServiceHook(SC_HANDLE service)
{
    if (const auto result = State().backend->DeleteServiceHook(service); result.has_value())
        return result.value();
    return originalDeleteService(service);
}

BOOL WINAPI CloseServiceHandleHook(SC_HANDLE service)
{
    const bool managerHandle = IsManagerHandle(service);
    if (const auto result = State().backend->CloseServiceHandleHook(service); result.has_value())
    {
        if (managerHandle && result.value()) UntrackManagerHandle(service);
        return result.value();
    }
    const BOOL result = originalCloseServiceHandle(service);
    if (managerHandle && result) UntrackManagerHandle(service);
    return result;
}

SC_HANDLE WINAPI OpenSCManagerWHook(const wchar_t* machineName, const wchar_t* databaseName, DWORD desiredAccess)
{
    SC_HANDLE manager = originalOpenSCManagerW(machineName, databaseName, desiredAccess);
    if (manager == nullptr)
    {
        if (const auto result = State().backend->OpenSCManagerWHook(machineName, databaseName, desiredAccess); result.has_value())
            manager = result.value();
    }
    if (manager != nullptr) TrackManagerHandle(manager);
    return manager;
}

HANDLE WINAPI CreateFileWHook(
    const wchar_t* fileName,
    DWORD desiredAccess,
    DWORD shareMode,
    SECURITY_ATTRIBUTES* securityAttributes,
    DWORD creationDisposition,
    DWORD flagsAndAttributes,
    HANDLE templateFile)
{
    const bool isDriver = fileName != nullptr && _wcsicmp(fileName, L"\\\\.\\mhyprot2") == 0;
    if (isDriver)
    {
        if (const auto result = State().backend->OpenDriverPipe(); result.has_value())
        {
            TrackDriverHandle(result.value());
            return result.value();
        }
        SetLastError(ERROR_NOT_ENOUGH_MEMORY);
        return INVALID_HANDLE_VALUE;
    }
    return originalCreateFileW(
        fileName, desiredAccess, shareMode, securityAttributes, creationDisposition, flagsAndAttributes, templateFile);
}

BOOL WINAPI CloseHandleHook(HANDLE handle)
{
    if (!IsDriverHandle(handle)) return originalCloseHandle(handle);

    std::lock_guard lock(State().ioctlMutex);
    if (!UntrackDriverHandle(handle))
    {
        SetLastError(ERROR_INVALID_HANDLE);
        return FALSE;
    }
    return originalCloseHandle(handle);
}

template <typename Original, typename Replacement>
bool AttachHook(Original& original, Replacement replacement, const char* name)
{
    const LONG status = DetourAttach(
        reinterpret_cast<void**>(&original),
        reinterpret_cast<void*>(replacement));
    if (status == NO_ERROR) return true;
    logging::Write("Win11 compatibility failed to attach %s (status %ld)", name, status);
    return false;
}

void ResolveServiceTargets()
{
    const HMODULE serviceHost = GetModuleHandleW(L"sechost.dll");
    if (serviceHost == nullptr) return;

#define RESOLVE_SERVICE_TARGET(name) \
    if (const FARPROC address = GetProcAddress(serviceHost, #name)) \
        original##name = reinterpret_cast<decltype(original##name)>(address)

    RESOLVE_SERVICE_TARGET(CreateServiceW);
    RESOLVE_SERVICE_TARGET(OpenServiceW);
    RESOLVE_SERVICE_TARGET(StartServiceW);
    RESOLVE_SERVICE_TARGET(QueryServiceStatus);
    RESOLVE_SERVICE_TARGET(ControlService);
    RESOLVE_SERVICE_TARGET(DeleteService);
    RESOLVE_SERVICE_TARGET(CloseServiceHandle);
    RESOLVE_SERVICE_TARGET(OpenSCManagerW);

#undef RESOLVE_SERVICE_TARGET
}
bool InstallHooks()
{
    ResolveServiceTargets();

    LONG status = DetourTransactionBegin();
    if (status != NO_ERROR)
    {
        logging::Write("Win11 compatibility could not begin Detours transaction (status %ld)", status);
        return false;
    }

    detour_threads::UpdateScope threadUpdates;
    status = threadUpdates.EnlistAll();
    const bool attached = status == NO_ERROR
        && AttachHook(originalDeviceIoControl, DeviceIoControlHook, "DeviceIoControl")
        && AttachHook(originalCreateServiceW, CreateServiceWHook, "CreateServiceW")
        && AttachHook(originalOpenServiceW, OpenServiceWHook, "OpenServiceW")
        && AttachHook(originalStartServiceW, StartServiceWHook, "StartServiceW")
        && AttachHook(originalQueryServiceStatus, QueryServiceStatusHook, "QueryServiceStatus")
        && AttachHook(originalControlService, ControlServiceHook, "ControlService")
        && AttachHook(originalDeleteService, DeleteServiceHook, "DeleteService")
        && AttachHook(originalCloseServiceHandle, CloseServiceHandleHook, "CloseServiceHandle")
        && AttachHook(originalOpenSCManagerW, OpenSCManagerWHook, "OpenSCManagerW")
        && AttachHook(originalCreateFileW, CreateFileWHook, "CreateFileW")
        && AttachHook(originalCloseHandle, CloseHandleHook, "CloseHandle");

    if (!attached)
    {
        if (status != NO_ERROR)
            logging::Write("Win11 compatibility could not enlist process threads (status %ld)", status);
        DetourTransactionAbort();
        return false;
    }

    status = DetourTransactionCommit();
    if (status != NO_ERROR)
    {
        logging::Write("Win11 compatibility could not commit Detours transaction (status %ld)", status);
        return false;
    }
    return true;
}
}

namespace win11_compat
{
bool Enable()
{
    std::lock_guard lock(State().installMutex);
    if (State().hooksInstalled) return true;

    State().backend = std::make_unique<EmulatorBackend>();
    if (!InstallHooks())
    {
        State().backend.reset();
        return false;
    }

    State().hooksInstalled = true;
    logging::Write("Integrated Win11 mhyprot2 compatibility hooks installed");
    return true;
}
}