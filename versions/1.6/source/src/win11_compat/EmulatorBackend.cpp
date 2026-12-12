#include <windows.h>
#include <psapi.h>
#include <shlwapi.h>

#include "PacketCrypt.h"
#include "EmulatorBackend.h"
#include "mhyprot2.h"

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <memory>
#include <new>
#include <vector>

namespace
{
bool IsMhyService(LPCWSTR serviceName)
{
    return serviceName != nullptr && _wcsicmp(serviceName, L"mhyprot2") == 0;
}

template <typename Request>
const Request* ReadRequest(const std::vector<uint8_t>& input, DWORD controlCode)
{
    if (input.size() == sizeof(Request))
        return reinterpret_cast<const Request*>(input.data());
    Common::Log(
        "Rejected %s request: expected %zu bytes, received %zu",
        IoctlToString(controlCode),
        sizeof(Request),
        input.size());
    return nullptr;
}

bool IsMemoryRangeAccessible(const void* address, size_t size, bool requireWrite)
{
    if (size == 0) return true;
    if (address == nullptr) return false;

    const uintptr_t start = reinterpret_cast<uintptr_t>(address);
    if (start > std::numeric_limits<uintptr_t>::max() - size) return false;
    const uintptr_t end = start + size;
    uintptr_t current = start;

    while (current < end)
    {
        MEMORY_BASIC_INFORMATION info = {};
        if (VirtualQuery(reinterpret_cast<const void*>(current), &info, sizeof(info)) == 0)
            return false;
        if (info.State != MEM_COMMIT || (info.Protect & (PAGE_GUARD | PAGE_NOACCESS)) != 0)
            return false;

        const DWORD protection = info.Protect & 0xFF;
        const bool readable = protection == PAGE_READONLY
            || protection == PAGE_READWRITE
            || protection == PAGE_WRITECOPY
            || protection == PAGE_EXECUTE_READ
            || protection == PAGE_EXECUTE_READWRITE
            || protection == PAGE_EXECUTE_WRITECOPY;
        const bool writable = protection == PAGE_READWRITE
            || protection == PAGE_WRITECOPY
            || protection == PAGE_EXECUTE_READWRITE
            || protection == PAGE_EXECUTE_WRITECOPY;
        if (!readable || (requireWrite && !writable)) return false;

        const uintptr_t regionStart = reinterpret_cast<uintptr_t>(info.BaseAddress);
        if (regionStart > std::numeric_limits<uintptr_t>::max() - info.RegionSize)
            return false;
        const uintptr_t regionEnd = regionStart + info.RegionSize;
        if (regionEnd <= current) return false;
        current = std::min(end, regionEnd);
    }
    return true;
}

std::vector<uint8_t> UInt32Response(uint32_t value)
{
    std::vector<uint8_t> output(sizeof(value));
    memcpy(output.data(), &value, sizeof(value));
    return output;
}

struct HeartbeatContext
{
    HANDLE stopEvent;
    HANDLE heartbeatEvent;
};

DWORD WINAPI HeartbeatThread(void* parameter)
{
    std::unique_ptr<HeartbeatContext> context(static_cast<HeartbeatContext*>(parameter));
    uint64_t iterations = 0;
    while (WaitForSingleObject(context->stopEvent, 100) == WAIT_TIMEOUT)
    {
        ++iterations;
        if (iterations % 30 == 11 && !SetEvent(context->heartbeatEvent))
        {
            Common::Log("Heartbeat SetEvent failed (error %lu)", GetLastError());
            break;
        }
    }
    CloseHandle(context->heartbeatEvent);
    return 0;
}
}

EmulatorBackend::~EmulatorBackend()
{
    StopHeartbeat();
    std::lock_guard lock(stateMutex_);
    for (void* allocation : sharedAllocations_)
        free(allocation);
    sharedAllocations_.clear();
    for (SC_HANDLE handle : serviceHandles_)
        CloseHandle(reinterpret_cast<HANDLE>(handle));
    serviceHandles_.clear();
    for (SC_HANDLE handle : managerHandles_)
        CloseHandle(reinterpret_cast<HANDLE>(handle));
    managerHandles_.clear();
    if (heartbeatThread_ == nullptr && heartbeatStopEvent_ != nullptr)
    {
        CloseHandle(heartbeatStopEvent_);
        heartbeatStopEvent_ = nullptr;
    }
}

std::optional<SC_HANDLE> EmulatorBackend::OpenSCManagerWHook(LPCWSTR machineName, LPCWSTR databaseName, DWORD)
{
    const bool localMachine = machineName == nullptr || machineName[0] == L'\0';
    const bool activeDatabase = databaseName == nullptr
        || _wcsicmp(databaseName, SERVICES_ACTIVE_DATABASEW) == 0;
    if (!localMachine || !activeDatabase) return {};

    HANDLE handle = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (handle == nullptr) return static_cast<SC_HANDLE>(nullptr);

    std::lock_guard lock(stateMutex_);
    managerHandles_.insert(reinterpret_cast<SC_HANDLE>(handle));
    return reinterpret_cast<SC_HANDLE>(handle);
}

std::optional<SC_HANDLE> EmulatorBackend::CreateServiceWHook(SC_HANDLE manager, LPCWSTR serviceName, DWORD)
{
    if (manager == nullptr || !IsMhyService(serviceName)) return {};

    HANDLE handle = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (handle == nullptr) return static_cast<SC_HANDLE>(nullptr);

    std::lock_guard lock(stateMutex_);
    serviceCreated_ = true;
    serviceDeleted_ = false;
    serviceRunning_ = false;
    serviceHandles_.insert(reinterpret_cast<SC_HANDLE>(handle));
    return reinterpret_cast<SC_HANDLE>(handle);
}

std::optional<SC_HANDLE> EmulatorBackend::OpenServiceWHook(SC_HANDLE manager, LPCWSTR serviceName, DWORD)
{
    if (manager == nullptr || !IsMhyService(serviceName)) return {};

    std::lock_guard lock(stateMutex_);
    if (!serviceCreated_ || serviceDeleted_)
    {
        SetLastError(ERROR_SERVICE_DOES_NOT_EXIST);
        return static_cast<SC_HANDLE>(nullptr);
    }

    HANDLE handle = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (handle == nullptr) return static_cast<SC_HANDLE>(nullptr);

    serviceHandles_.insert(reinterpret_cast<SC_HANDLE>(handle));
    return reinterpret_cast<SC_HANDLE>(handle);
}

std::optional<BOOL> EmulatorBackend::StartServiceWHook(SC_HANDLE service)
{
    std::lock_guard lock(stateMutex_);
    if (!serviceHandles_.contains(service)) return {};
    if (!serviceCreated_ || serviceDeleted_)
    {
        SetLastError(ERROR_SERVICE_DOES_NOT_EXIST);
        return FALSE;
    }
    serviceRunning_ = true;
    return TRUE;
}

std::optional<BOOL> EmulatorBackend::QueryServiceStatusHook(
    SC_HANDLE service,
    LPSERVICE_STATUS serviceStatus)
{
    std::lock_guard lock(stateMutex_);
    if (!serviceHandles_.contains(service)) return {};
    if (serviceStatus == nullptr)
    {
        SetLastError(ERROR_INVALID_PARAMETER);
        return FALSE;
    }
    if (!serviceCreated_ || serviceDeleted_)
    {
        SetLastError(ERROR_SERVICE_DOES_NOT_EXIST);
        return FALSE;
    }

    *serviceStatus = {};
    serviceStatus->dwServiceType = SERVICE_KERNEL_DRIVER;
    serviceStatus->dwCurrentState = serviceRunning_ ? SERVICE_RUNNING : SERVICE_STOPPED;
    serviceStatus->dwControlsAccepted = SERVICE_ACCEPT_STOP;
    serviceStatus->dwWin32ExitCode = NO_ERROR;
    return TRUE;
}

std::optional<BOOL> EmulatorBackend::ControlServiceHook(
    SC_HANDLE service,
    DWORD control,
    LPSERVICE_STATUS serviceStatus)
{
    {
        std::lock_guard lock(stateMutex_);
        if (!serviceHandles_.contains(service)) return {};
        if (serviceStatus == nullptr)
        {
            SetLastError(ERROR_INVALID_PARAMETER);
            return FALSE;
        }
        if (control != SERVICE_CONTROL_STOP)
        {
            SetLastError(ERROR_INVALID_SERVICE_CONTROL);
            return FALSE;
        }
        if (!serviceCreated_ || serviceDeleted_)
        {
            SetLastError(ERROR_SERVICE_DOES_NOT_EXIST);
            return FALSE;
        }
        serviceRunning_ = false;
    }
    StopHeartbeat();

    *serviceStatus = {};
    serviceStatus->dwServiceType = SERVICE_KERNEL_DRIVER;
    serviceStatus->dwCurrentState = SERVICE_STOPPED;
    serviceStatus->dwControlsAccepted = SERVICE_ACCEPT_STOP;
    serviceStatus->dwWin32ExitCode = NO_ERROR;
    return TRUE;
}

std::optional<BOOL> EmulatorBackend::DeleteServiceHook(SC_HANDLE service)
{
    {
        std::lock_guard lock(stateMutex_);
        if (!serviceHandles_.contains(service)) return {};
        if (!serviceCreated_ || serviceDeleted_)
        {
            SetLastError(ERROR_SERVICE_DOES_NOT_EXIST);
            return FALSE;
        }
        serviceCreated_ = false;
        serviceDeleted_ = true;
        serviceRunning_ = false;
    }
    StopHeartbeat();
    return TRUE;
}

std::optional<BOOL> EmulatorBackend::CloseServiceHandleHook(SC_HANDLE service)
{
    bool tracked = false;
    {
        std::lock_guard lock(stateMutex_);
        tracked = serviceHandles_.erase(service) != 0;
        if (!tracked) tracked = managerHandles_.erase(service) != 0;
    }
    if (!tracked) return {};
    return CloseHandle(reinterpret_cast<HANDLE>(service));
}
std::optional<HANDLE> EmulatorBackend::OpenDriverPipe()
{
    HANDLE handle = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (handle == nullptr)
    {
        Common::Log("Could not create emulated mhyprot2 device handle (error %lu)", GetLastError());
        return {};
    }
    return handle;
}

std::optional<std::vector<uint8_t>> EmulatorBackend::DriverInit(LPVOID input)
{
    if (input == nullptr) return {};
    const auto* values = static_cast<const uint64_t*>(input);
    const uint64_t value = PacketCrypt::Init(values[1] ^ 0xEBBAAEF4FFF89042);
    if (!PacketCrypt::IsInitialized()) return {};
    std::vector<uint8_t> output(sizeof(value));
    memcpy(output.data(), &value, sizeof(value));
    return output;
}

bool EmulatorBackend::StartHeartbeat(HANDLE heartbeatEvent)
{
    if (heartbeatEvent == nullptr || heartbeatEvent == INVALID_HANDLE_VALUE)
        return false;

    std::lock_guard lock(stateMutex_);
    if (heartbeatThread_ != nullptr)
    {
        const DWORD wait = WaitForSingleObject(heartbeatThread_, 0);
        if (wait == WAIT_TIMEOUT) return true;
        CloseHandle(heartbeatThread_);
        heartbeatThread_ = nullptr;
    }

    if (heartbeatStopEvent_ == nullptr)
    {
        heartbeatStopEvent_ = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        if (heartbeatStopEvent_ == nullptr)
        {
            Common::Log("Could not create heartbeat stop event (error %lu)", GetLastError());
            return false;
        }
    }
    ResetEvent(heartbeatStopEvent_);

    HANDLE duplicatedHeartbeat = nullptr;
    if (!DuplicateHandle(
            GetCurrentProcess(), heartbeatEvent,
            GetCurrentProcess(), &duplicatedHeartbeat,
            0, FALSE, DUPLICATE_SAME_ACCESS))
    {
        Common::Log("Could not duplicate heartbeat event (error %lu)", GetLastError());
        return false;
    }

    auto* context = new (std::nothrow) HeartbeatContext{heartbeatStopEvent_, duplicatedHeartbeat};
    if (context == nullptr)
    {
        CloseHandle(duplicatedHeartbeat);
        return false;
    }

    heartbeatThread_ = CreateThread(nullptr, 0, HeartbeatThread, context, 0, nullptr);
    if (heartbeatThread_ == nullptr)
    {
        Common::Log("Could not create heartbeat thread (error %lu)", GetLastError());
        CloseHandle(duplicatedHeartbeat);
        delete context;
        return false;
    }
    return true;
}

void EmulatorBackend::StopHeartbeat()
{
    std::lock_guard lock(stateMutex_);
    if (heartbeatThread_ == nullptr) return;

    SetEvent(heartbeatStopEvent_);
    const DWORD wait = WaitForSingleObject(heartbeatThread_, 2000);
    if (wait != WAIT_OBJECT_0)
    {
        Common::Log("Heartbeat thread did not stop cleanly (wait status %lu)", wait);
        return;
    }
    CloseHandle(heartbeatThread_);
    heartbeatThread_ = nullptr;
}

std::optional<std::vector<uint8_t>> EmulatorBackend::HandleIOCTLRequest(
    DWORD controlCode,
    std::vector<uint8_t> input)
{
    std::optional<std::vector<uint8_t>> output;

    switch (static_cast<MhyProt2Ioctl>(controlCode))
    {
    case MhyProt2Ioctl::HeartBeat:
    {
        std::vector<uint8_t> response(sizeof(uint64_t));
        const uint64_t value = 0xC8;
        memcpy(response.data(), &value, sizeof(value));
        output = std::move(response);
        break;
    }
    case MhyProt2Ioctl::HeartBeat2:
    {
        std::vector<uint8_t> response(sizeof(uint64_t));
        const uint64_t value = 2;
        memcpy(response.data(), &value, sizeof(value));
        output = std::move(response);
        break;
    }
    case MhyProt2Ioctl::GetDriverStatus:
    case MhyProt2Ioctl::GetDriverVersion:
        output = UInt32Response(0);
        break;

    case MhyProt2Ioctl::ListProcessModule:
    {
        const auto* request = ReadRequest<ListProcessModuleRequest>(input, controlCode);
        if (request == nullptr || request->pid != GetCurrentProcessId()) return {};

        HMODULE moduleHandles[512] = {};
        DWORD moduleBytes = 0;
        if (!EnumProcessModules(GetCurrentProcess(), moduleHandles, sizeof(moduleHandles), &moduleBytes))
        {
            Common::Log("EnumProcessModules failed (error %lu)", GetLastError());
            return {};
        }

        std::vector<ListProcessModuleResponse> modules;
        const size_t moduleCount = std::min<size_t>(
            moduleBytes / sizeof(HMODULE),
            sizeof(moduleHandles) / sizeof(moduleHandles[0]));
        modules.reserve(moduleCount);
        for (size_t index = 0; index < moduleCount; ++index)
        {
            MODULEINFO moduleInfo = {};
            if (!GetModuleInformation(GetCurrentProcess(), moduleHandles[index], &moduleInfo, sizeof(moduleInfo)))
                continue;

            ListProcessModuleResponse response = {};
            response.base = moduleHandles[index];
            response.size = moduleInfo.SizeOfImage;
            GetModuleFileNameW(moduleHandles[index], response.path, MAX_PATH);
            wcsncpy_s(response.name, PathFindFileNameW(response.path), _TRUNCATE);
            modules.push_back(response);
        }

        const bool includeEntries = modules.size() <= request->max_count;
        std::vector<uint8_t> response(sizeof(uint32_t)
            + (includeEntries ? modules.size() * sizeof(ListProcessModuleResponse) : 0));
        const uint32_t count = static_cast<uint32_t>(modules.size());
        memcpy(response.data(), &count, sizeof(count));
        if (includeEntries && !modules.empty())
            memcpy(response.data() + sizeof(count), modules.data(), modules.size() * sizeof(ListProcessModuleResponse));
        output = std::move(response);
        break;
    }

    case MhyProt2Ioctl::EnumProcessList:
    {
        const auto* request = ReadRequest<EnumProcessListRequest>(input, controlCode);
        if (request == nullptr) return {};

        FILETIME creationTime = {};
        FILETIME exitTime = {};
        FILETIME kernelTime = {};
        FILETIME userTime = {};
        if (!GetProcessTimes(GetCurrentProcess(), &creationTime, &exitTime, &kernelTime, &userTime))
        {
            Common::Log("GetProcessTimes failed (error %lu)", GetLastError());
            return {};
        }

        EnumProcessListResponse entry = {};
        memcpy(&entry.create_time, &creationTime, sizeof(entry.create_time));
        entry.eprocess = reinterpret_cast<void*>(static_cast<uintptr_t>(0xFFFF8002B86962E0));
        entry.pid = static_cast<int>(GetCurrentProcessId());
        entry.is_64bit = true;
        GetModuleFileNameW(nullptr, entry.path, MAX_PATH);

        const bool includeEntry = request->max_count >= 1;
        std::vector<uint8_t> response(sizeof(uint32_t) + (includeEntry ? sizeof(entry) : 0));
        const uint32_t count = 1;
        memcpy(response.data(), &count, sizeof(count));
        if (includeEntry) memcpy(response.data() + sizeof(count), &entry, sizeof(entry));
        output = std::move(response);
        break;
    }

    case MhyProt2Ioctl::RWMemory:
    {
        const auto* request = ReadRequest<RWMemoryRequest>(input, controlCode);
        if (request == nullptr) return {};

        uint32_t copied = 0;
        if (request->target_pid == GetCurrentProcessId()
            && IsMemoryRangeAccessible(request->from_addr, request->size, false)
            && IsMemoryRangeAccessible(request->to_addr, request->size, true))
        {
            memcpy(request->to_addr, request->from_addr, request->size);
            copied = request->size;
        }
        output = UInt32Response(copied);
        break;
    }

    case MhyProt2Ioctl::MDL:
    {
        const auto* request = ReadRequest<MDLRequest>(input, controlCode);
        if (request == nullptr || !StartHeartbeat(request->heartbeat_event)) return {};

        MDLResponse response = {};
        response.image_shared_mem = reinterpret_cast<void*>(static_cast<uintptr_t>(0xCAFEBEBECAFEBEBE));
        response.process_shared_mem = reinterpret_cast<void*>(static_cast<uintptr_t>(0xCAFEB0BACAFEB0BA));
        response.thread_shared_mem = reinterpret_cast<void*>(static_cast<uintptr_t>(0xCAFED00DCAFED00D));
        std::vector<uint8_t> bytes(sizeof(response));
        memcpy(bytes.data(), &response, sizeof(response));
        output = std::move(bytes);
        break;
    }

    case MhyProt2Ioctl::FreeSharedMemory:
    {
        const auto* request = ReadRequest<FreeSharedMemoryRequest>(input, controlCode);
        if (request == nullptr || request->shared_mem == nullptr) return {};

        bool owned = false;
        {
            std::lock_guard lock(stateMutex_);
            const auto allocation = sharedAllocations_.find(request->shared_mem);
            if (allocation != sharedAllocations_.end())
            {
                sharedAllocations_.erase(allocation);
                owned = true;
            }
        }
        if (!owned)
        {
            Common::Log("Rejected FreeSharedMemory for an unowned pointer");
            return {};
        }
        free(request->shared_mem);
        output = UInt32Response(0);
        break;
    }

    case MhyProt2Ioctl::GetProcessHandles:
    {
        const auto* request = ReadRequest<GetProcessHandlesRequest>(input, controlCode);
        if (request == nullptr) return {};
        GetProcessHandlesResponse response = {};
        response.status = 0xFFFFFFFF;
        std::vector<uint8_t> bytes(sizeof(response));
        memcpy(bytes.data(), &response, sizeof(response));
        output = std::move(bytes);
        break;
    }

    case MhyProt2Ioctl::EnumDrivers:
    {
        const auto* request = ReadRequest<EnumDriversRequest>(input, controlCode);
        if (request == nullptr || request->unk1 != 0 || request->unk2 != 0) return {};

        LPVOID driverAddresses[512] = {};
        DWORD driverBytes = 0;
        if (!EnumDeviceDrivers(driverAddresses, sizeof(driverAddresses), &driverBytes))
        {
            Common::Log("EnumDeviceDrivers failed (error %lu)", GetLastError());
            return {};
        }

        std::vector<EnumDriversEntry> drivers;
        const size_t driverCount = std::min<size_t>(
            driverBytes / sizeof(LPVOID),
            sizeof(driverAddresses) / sizeof(driverAddresses[0]));
        drivers.reserve(driverCount);
        for (size_t index = 0; index < driverCount; ++index)
        {
            EnumDriversEntry entry = {};
            entry.base = driverAddresses[index];
            entry.size = 0x420000;
            GetDeviceDriverFileNameW(driverAddresses[index], entry.path, sizeof(entry.path) / sizeof(wchar_t));
            drivers.push_back(entry);
        }

        EnumDriversResponse response = {};
        response.status = 0;
        response.count = static_cast<uint32_t>(drivers.size());
        response.kernel_mem = reinterpret_cast<void*>(static_cast<uintptr_t>(0xDEAD2BADDEAD2BAD));
        response.pmdl = reinterpret_cast<void*>(static_cast<uintptr_t>(0xDEADD00DDEADD00D));
        if (!drivers.empty())
        {
            response.shared_mem = static_cast<EnumDriversEntry*>(malloc(drivers.size() * sizeof(EnumDriversEntry)));
            if (response.shared_mem == nullptr) return {};
            memcpy(response.shared_mem, drivers.data(), drivers.size() * sizeof(EnumDriversEntry));
            std::lock_guard lock(stateMutex_);
            sharedAllocations_.insert(response.shared_mem);
        }

        std::vector<uint8_t> bytes(sizeof(response));
        memcpy(bytes.data(), &response, sizeof(response));
        output = std::move(bytes);
        break;
    }

    default:
        Common::Log("Rejected unsupported ioctl 0x%x (%s)", controlCode, IoctlToString(controlCode));
        return {};
    }

    if (!output.has_value()) return {};
    return PacketCrypt::Encrypt(output->data(), output->size());
}

void EmulatorBackend::HandleIOCTLResponse(
    DWORD controlCode,
    std::vector<uint8_t> input,
    std::vector<uint8_t> output)
{
    if (controlCode == static_cast<DWORD>(MhyProt2Ioctl::HeartBeat)
        || controlCode == static_cast<DWORD>(MhyProt2Ioctl::HeartBeat2))
        return;
    Common::Log(
        "%s completed (request %zu bytes, response %zu bytes)",
        IoctlToString(controlCode),
        input.size(),
        output.size());
}