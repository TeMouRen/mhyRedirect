#pragma once

#include <Windows.h>
#include <cstdint>
#include <string_view>

namespace il2cpp
{
enum class InitializeState
{
    Waiting,
    Ready,
    DiagnosticOnly
};

struct ManagedString
{
    void* klass;
    void* monitor;
    int32_t length;
    wchar_t chars[1];
};

InitializeState Initialize(HMODULE userAssembly);
ManagedString* NewString(std::wstring_view value);
}
