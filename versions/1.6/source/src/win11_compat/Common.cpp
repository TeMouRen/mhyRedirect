#include "Common.h"

#include "../log.hpp"

#include <TlHelp32.h>
#include <algorithm>
#include <cctype>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <string>

namespace
{
void FormatMessage(char* output, size_t outputSize, const char* format, va_list args)
{
    _vsnprintf_s(output, outputSize, _TRUNCATE, format, args);
    size_t length = strlen(output);
    while (length > 0 && (output[length - 1] == '\r' || output[length - 1] == '\n'))
        output[--length] = '\0';
}
}

namespace Common
{
void Log(const char* format, ...)
{
    char message[2048] = {};
    va_list args;
    va_start(args, format);
    FormatMessage(message, sizeof(message), format, args);
    va_end(args);
    logging::Write("[Win11 compat] %s", message);
}

void Hexdump(const void* data, size_t size)
{
    const auto* bytes = static_cast<const unsigned char*>(data);
    for (size_t offset = 0; offset < size; offset += 16)
    {
        char line[128] = {};
        size_t used = static_cast<size_t>(_snprintf_s(
            line, sizeof(line), _TRUNCATE, "%06zx: ", offset));
        for (size_t index = 0; index < 16 && used < sizeof(line); ++index)
        {
            used += static_cast<size_t>(_snprintf_s(
                line + used,
                sizeof(line) - used,
                _TRUNCATE,
                offset + index < size ? "%02x " : "   ",
                offset + index < size ? bytes[offset + index] : 0));
        }
        if (used + 2 < sizeof(line)) line[used++] = ' ';
        for (size_t index = 0; index < 16 && offset + index < size && used + 1 < sizeof(line); ++index)
        {
            const unsigned char value = bytes[offset + index];
            line[used++] = std::isprint(value) ? static_cast<char>(value) : '.';
        }
        line[used] = '\0';
        Log("%s", line);
    }
}

std::wstring PIDToProcessName(DWORD pid)
{
    const HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snapshot == INVALID_HANDLE_VALUE)
    {
        Log("CreateToolhelp32Snapshot failed (error %lu)", GetLastError());
        return L"???";
    }

    std::wstring result = L"???";
    PROCESSENTRY32W entry = {};
    entry.dwSize = sizeof(entry);
    if (Process32FirstW(snapshot, &entry))
    {
        do
        {
            if (entry.th32ProcessID == pid)
            {
                result = entry.szExeFile;
                break;
            }
        } while (Process32NextW(snapshot, &entry));
    }
    CloseHandle(snapshot);
    return result;
}
}
