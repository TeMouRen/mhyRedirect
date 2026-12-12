#pragma once

#include "Backend.h"

#include <mutex>
#include <unordered_set>

class EmulatorBackend : public Backend
{
public:
    ~EmulatorBackend() override;

    std::optional<SC_HANDLE> OpenSCManagerWHook(LPCWSTR lpMachineName, LPCWSTR lpDatabaseName, DWORD dwDesiredAccess) override;
    std::optional<SC_HANDLE> CreateServiceWHook(SC_HANDLE hManager, LPCWSTR lpServiceName, DWORD dwDesiredAccess) override;
    std::optional<SC_HANDLE> OpenServiceWHook(SC_HANDLE hManager, LPCWSTR lpServiceName, DWORD dwDesiredAccess) override;
    std::optional<BOOL> StartServiceWHook(SC_HANDLE hService) override;
    std::optional<BOOL> QueryServiceStatusHook(SC_HANDLE hService, LPSERVICE_STATUS lpServiceStatus) override;
    std::optional<BOOL> ControlServiceHook(SC_HANDLE hService, DWORD dwControl, LPSERVICE_STATUS lpServiceStatus) override;
    std::optional<BOOL> DeleteServiceHook(SC_HANDLE hService) override;
    std::optional<BOOL> CloseServiceHandleHook(SC_HANDLE hService) override;

    std::optional<HANDLE> OpenDriverPipe() override;
    std::optional<std::vector<uint8_t>> DriverInit(LPVOID input) override;
    std::optional<std::vector<uint8_t>> HandleIOCTLRequest(DWORD controlCode, std::vector<uint8_t> input) override;
    void HandleIOCTLResponse(DWORD controlCode, std::vector<uint8_t> input, std::vector<uint8_t> output) override;

private:
    bool StartHeartbeat(HANDLE heartbeatEvent);
    void StopHeartbeat();

    std::mutex stateMutex_;
    bool serviceCreated_ = false;
    bool serviceDeleted_ = false;
    bool serviceRunning_ = false;
    std::unordered_set<SC_HANDLE> managerHandles_;
    std::unordered_set<SC_HANDLE> serviceHandles_;
    HANDLE heartbeatThread_ = nullptr;
    HANDLE heartbeatStopEvent_ = nullptr;
    std::unordered_set<void*> sharedAllocations_;
};