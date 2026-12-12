#include "log.hpp"

#include <Windows.h>
#include <cstdarg>
#include <cstdio>
#include <filesystem>
#include <mutex>

namespace
{
std::filesystem::path logPath = L"redirect40.log";
std::mutex logMutex;
bool fileEnabled = false;
bool consoleEnabled = false;

void WriteRaw(const char* text)
{
    if (fileEnabled)
    {
        HANDLE file = CreateFileW(
            logPath.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE,
            nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file != INVALID_HANDLE_VALUE)
        {
            DWORD written = 0;
            WriteFile(file, text, static_cast<DWORD>(strlen(text)), &written, nullptr);
            CloseHandle(file);
        }
    }
    OutputDebugStringA(text);
    if (consoleEnabled)
    {
        std::fputs(text, stdout);
        std::fflush(stdout);
    }
}
}

namespace logging
{
void Initialize(const std::filesystem::path& directory)
{
    logPath = directory / L"redirect40.log";
}

void EnableFile(bool enabled)
{
    fileEnabled = enabled;
}

void EnableConsole(bool enabled)
{
    if (!enabled || consoleEnabled) return;
    if (GetConsoleWindow() == nullptr) AllocConsole();
    FILE* stream = nullptr;
    freopen_s(&stream, "CONOUT$", "w", stdout);
    freopen_s(&stream, "CONOUT$", "w", stderr);
    SetConsoleTitleW(L"Genshin 4.0 Proxy-Free Patch");
    consoleEnabled = true;
}

void Write(const char* format, ...)
{
    char message[2048] = {};
    va_list args;
    va_start(args, format);
    _vsnprintf_s(message, sizeof(message), _TRUNCATE, format, args);
    va_end(args);

    SYSTEMTIME time = {};
    GetLocalTime(&time);
    char line[2300] = {};
    _snprintf_s(
        line, sizeof(line), _TRUNCATE, "[%02u:%02u:%02u.%03u] %s\r\n",
        time.wHour, time.wMinute, time.wSecond, time.wMilliseconds, message);
    std::lock_guard lock(logMutex);
    WriteRaw(line);
}
}
