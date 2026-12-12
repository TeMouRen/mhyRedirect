#pragma once

#include <string>
#include <string_view>

namespace rsa_keys
{
enum class KeyRole
{
    None,
    Auth,
    Signing,
};

const char* RoleName(KeyRole role);

std::string_view DefaultAuthPublicKeyXml();
std::string_view DefaultSigningPublicKeyXml();

bool IsPublicKeyXml(std::string_view xml);
bool TryGetPublicModulus(std::string_view xml, std::string& modulus);
bool TryGetPublicModulus(std::wstring_view xml, std::wstring& modulus);

KeyRole ClassifyOriginalKey(std::wstring_view xml);
bool RewritePublicKey(
    std::wstring_view xml,
    std::wstring_view replacementModulus,
    std::wstring& rewritten);
}
