#include "il2cpp.hpp"
#include "log.hpp"

#include <cstring>

namespace
{
using DomainGetFn = void* (*)();
using DomainGetAssembliesFn = void** (*)(void*, size_t*);
using AssemblyGetImageFn = void* (*)(void*);
using ImageGetNameFn = const char* (*)(void*);
using ClassFromNameFn = void* (*)(void*, const char*, const char*);
using ClassGetMethodFromNameFn = void* (*)(void*, const char*, int);
using StringNewUtf16Fn = il2cpp::ManagedString* (*)(const wchar_t*, int32_t);

DomainGetFn domainGet = nullptr;
DomainGetAssembliesFn domainGetAssemblies = nullptr;
AssemblyGetImageFn assemblyGetImage = nullptr;
ImageGetNameFn imageGetName = nullptr;
ClassFromNameFn classFromName = nullptr;
ClassGetMethodFromNameFn classGetMethodFromName = nullptr;
StringNewUtf16Fn stringNewUtf16 = nullptr;

template <typename T>
bool Resolve(HMODULE module, const char* name, T& output)
{
    output = reinterpret_cast<T>(GetProcAddress(module, name));
    if (output == nullptr) logging::Write("Missing IL2CPP export: %s", name);
    return output != nullptr;
}

void* FindImage(const char* expectedName)
{
    void* domain = domainGet();
    if (domain == nullptr) return nullptr;
    size_t count = 0;
    void** assemblies = domainGetAssemblies(domain, &count);
    if (assemblies == nullptr) return nullptr;
    for (size_t index = 0; index < count; ++index)
    {
        void* image = assemblyGetImage(assemblies[index]);
        if (image == nullptr) continue;
        const char* name = imageGetName(image);
        if (name != nullptr && std::strcmp(name, expectedName) == 0) return image;
    }
    return nullptr;
}
}

namespace il2cpp
{
bool Initialize(HMODULE userAssembly)
{
    return Resolve(userAssembly, "il2cpp_domain_get", domainGet)
        && Resolve(userAssembly, "il2cpp_domain_get_assemblies", domainGetAssemblies)
        && Resolve(userAssembly, "il2cpp_assembly_get_image", assemblyGetImage)
        && Resolve(userAssembly, "il2cpp_image_get_name", imageGetName)
        && Resolve(userAssembly, "il2cpp_class_from_name", classFromName)
        && Resolve(userAssembly, "il2cpp_class_get_method_from_name", classGetMethodFromName)
        && Resolve(userAssembly, "il2cpp_string_new_utf16", stringNewUtf16);
}


void* FindMethod(const char* imageName, const char* namespc, const char* className, const char* methodName, int argumentCount)
{
    void* image = FindImage(imageName);
    if (image == nullptr) return nullptr;
    void* klass = classFromName(image, namespc, className);
    if (klass == nullptr) return nullptr;
    void* methodInfo = classGetMethodFromName(klass, methodName, argumentCount);
    if (methodInfo == nullptr) return nullptr;
    return *reinterpret_cast<void**>(methodInfo);
}

ManagedString* NewString(std::wstring_view value)
{
    if (stringNewUtf16 == nullptr || value.size() > INT32_MAX) return nullptr;
    return stringNewUtf16(value.data(), static_cast<int32_t>(value.size()));
}
}
