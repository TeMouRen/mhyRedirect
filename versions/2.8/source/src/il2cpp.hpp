#pragma once

#include <Windows.h>
#include <cstdint>
#include <string>
#include <string_view>

namespace il2cpp
{
struct ResolvedMethod
{
    void* methodPointer;
    const void* methodInfo;
};

struct ManagedString
{
    void* klass;
    void* monitor;
    int32_t length;
    wchar_t chars[1];
};

bool Initialize(HMODULE userAssembly);
ResolvedMethod FindMethodDetails(const char* imageName, const char* namespc, const char* className, const char* methodName, int argumentCount);
void* FindMethod(const char* imageName, const char* namespc, const char* className, const char* methodName, int argumentCount);
void* FindUniqueMethodAnyImage(
    const char* namespc,
    const char* className,
    const char* methodName,
    int argumentCount,
    std::string& imageName);
ManagedString* NewString(std::wstring_view value);
}
