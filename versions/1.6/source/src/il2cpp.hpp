#pragma once

#include <Windows.h>
#include <cstdint>
#include <string_view>

namespace il2cpp
{
struct ManagedString
{
    void* klass;
    void* monitor;
    int32_t length;
    wchar_t chars[1];
};

bool Initialize(HMODULE userAssembly);
void* FindMethod(const char* imageName, const char* namespc, const char* className, const char* methodName, int argumentCount);
ManagedString* NewString(std::wstring_view value);
}
