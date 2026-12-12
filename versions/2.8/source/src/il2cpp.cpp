#include "il2cpp.hpp"
#include "log.hpp"

#include <cstring>
#include <string>
#include <string_view>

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
HMODULE codeModule = nullptr;

struct MethodInfoPrefix
{
    void* methodPointer;
};

bool IsExecutableCodeAddress(const void* address);

il2cpp::ResolvedMethod FindMethodInImage(void* image, const char* namespc, const char* className, const char* methodName, int argumentCount)
{
    void* klass = classFromName(image, namespc, className);
    if (klass == nullptr) return {};
    void* methodInfo = classGetMethodFromName(klass, methodName, argumentCount);
    if (methodInfo == nullptr) return {};
    void* methodPointer = static_cast<MethodInfoPrefix*>(methodInfo)->methodPointer;
    if (!IsExecutableCodeAddress(methodPointer)) return {};
    return { methodPointer, methodInfo };
}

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

bool IsExecutableCodeAddress(const void* address)
{
    if (codeModule == nullptr || address == nullptr) return false;

    const auto* base = reinterpret_cast<const unsigned char*>(codeModule);
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew <= 0) return false;
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE || nt->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC)
        return false;

    const auto* candidate = reinterpret_cast<const unsigned char*>(address);
    const auto* section = IMAGE_FIRST_SECTION(nt);
    for (WORD index = 0; index < nt->FileHeader.NumberOfSections; ++index, ++section)
    {
        if ((section->Characteristics & IMAGE_SCN_MEM_EXECUTE) == 0) continue;
        const auto* start = base + section->VirtualAddress;
        const size_t size = section->Misc.VirtualSize;
        if (candidate >= start && candidate < start + size) return true;
    }
    return false;
}

}

namespace il2cpp
{
bool Initialize(HMODULE userAssembly)
{
    codeModule = userAssembly;
    return Resolve(userAssembly, "il2cpp_domain_get", domainGet)
        && Resolve(userAssembly, "il2cpp_domain_get_assemblies", domainGetAssemblies)
        && Resolve(userAssembly, "il2cpp_assembly_get_image", assemblyGetImage)
        && Resolve(userAssembly, "il2cpp_image_get_name", imageGetName)
        && Resolve(userAssembly, "il2cpp_class_from_name", classFromName)
        && Resolve(userAssembly, "il2cpp_class_get_method_from_name", classGetMethodFromName)
        && Resolve(userAssembly, "il2cpp_string_new_utf16", stringNewUtf16);
}


ResolvedMethod FindMethodDetails(const char* imageName, const char* namespc, const char* className, const char* methodName, int argumentCount)
{
    void* image = FindImage(imageName);
    if (image == nullptr) return {};
    return FindMethodInImage(image, namespc, className, methodName, argumentCount);
}

void* FindMethod(const char* imageName, const char* namespc, const char* className, const char* methodName, int argumentCount)
{
    return FindMethodDetails(imageName, namespc, className, methodName, argumentCount).methodPointer;
}

void* FindUniqueMethodAnyImage(
    const char* namespc,
    const char* className,
    const char* methodName,
    int argumentCount,
    std::string& resolvedImageName)
{
    resolvedImageName.clear();
    void* domain = domainGet();
    if (domain == nullptr) return nullptr;
    size_t count = 0;
    void** assemblies = domainGetAssemblies(domain, &count);
    if (assemblies == nullptr) return nullptr;
    void* resolvedMethod = nullptr;
    for (size_t index = 0; index < count; ++index)
    {
        void* image = assemblyGetImage(assemblies[index]);
        if (image == nullptr) continue;
        const ResolvedMethod method = FindMethodInImage(image, namespc, className, methodName, argumentCount);
        if (method.methodPointer == nullptr) continue;

        const char* currentImageName = imageGetName(image);
        if (resolvedMethod != nullptr)
        {
            logging::Write(
                "IL2CPP method %s.%s.%s has multiple executable matches (%s and %s)",
                namespc,
                className,
                methodName,
                resolvedImageName.c_str(),
                currentImageName != nullptr ? currentImageName : "<unnamed>");
            resolvedImageName.clear();
            return nullptr;
        }
        resolvedMethod = method.methodPointer;
        resolvedImageName = currentImageName != nullptr ? currentImageName : "<unnamed>";
    }
    return resolvedMethod;
}

ManagedString* NewString(std::wstring_view value)
{
    if (stringNewUtf16 == nullptr || value.size() > INT32_MAX) return nullptr;
    return stringNewUtf16(value.data(), static_cast<int32_t>(value.size()));
}
}
