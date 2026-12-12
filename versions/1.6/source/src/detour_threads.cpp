#include "detour_threads.hpp"

#include <TlHelp32.h>

#include "detours.h"

namespace detour_threads
{
UpdateScope::~UpdateScope()
{
    for (const HANDLE handle : handles_)
        CloseHandle(handle);
}

LONG UpdateScope::EnlistAll()
{
    LONG status = DetourUpdateThread(GetCurrentThread());
    if (status != NO_ERROR) return status;

    const HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    if (snapshot == INVALID_HANDLE_VALUE) return static_cast<LONG>(GetLastError());

    const DWORD processId = GetCurrentProcessId();
    const DWORD currentThreadId = GetCurrentThreadId();
    THREADENTRY32 entry = {};
    entry.dwSize = sizeof(entry);
    if (!Thread32First(snapshot, &entry))
    {
        const LONG error = static_cast<LONG>(GetLastError());
        CloseHandle(snapshot);
        return error;
    }

    do
    {
        if (entry.th32OwnerProcessID != processId || entry.th32ThreadID == currentThreadId)
            continue;

        HANDLE thread = OpenThread(
            THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_SET_CONTEXT | THREAD_QUERY_INFORMATION,
            FALSE,
            entry.th32ThreadID);
        if (thread == nullptr)
        {
            const LONG error = static_cast<LONG>(GetLastError());
            if (error == ERROR_INVALID_PARAMETER) continue;
            CloseHandle(snapshot);
            return error;
        }

        status = DetourUpdateThread(thread);
        if (status != NO_ERROR)
        {
            CloseHandle(thread);
            CloseHandle(snapshot);
            return status;
        }
        handles_.push_back(thread);
    } while (Thread32Next(snapshot, &entry));

    CloseHandle(snapshot);
    return NO_ERROR;
}
}
