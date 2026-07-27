#include "rsa_keys.hpp"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <iterator>

namespace
{
constexpr std::string_view kGrasscutterPublicKey =
    "<RSAKeyValue><Modulus>xbbx2m1feHyrQ7jP+8mtDF/pyYLrJWKWAdEv3wZrOtjOZzeLGPzsmkcgncgoRhX4dT+1itSMR9j9m0/OwsH2UoF6U32LxCOQWQD1AMgIZjAkJeJvFTrtn8fMQ1701CkbaLTVIjRMlTw8kNXvNA/A9UatoiDmi4TFG6mrxTKZpIcTInvPEpkK2A7Qsp1E4skFK8jmysy7uRhMaYHtPTsBvxP0zn3lhKB3W+HTqpneewXWHjCDfL7Nbby91jbz5EKPZXWLuhXIvR1Cu4tiruorwXJxmXaP1HQZonytECNU/UOzP6GNLdq0eFDE4b04Wjp396551G99YiFP2nqHVJ5OMQ==</Modulus><Exponent>AQAB</Exponent></RSAKeyValue>";
}

namespace rsa_keys
{
Kind Classify(std::wstring_view xml)
{
    if (xml.find(L"<RSAKeyValue>") == std::wstring_view::npos) return Kind::None;
    return xml.find(L"<InverseQ>") == std::wstring_view::npos ? Kind::Public : Kind::Private;
}

std::string ReadAsciiKeyFile(const std::filesystem::path& path)
{
    std::ifstream input(path, std::ios::binary);
    if (!input) return {};
    std::string value((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
    if (value.size() >= 3 && static_cast<unsigned char>(value[0]) == 0xEF
        && static_cast<unsigned char>(value[1]) == 0xBB
        && static_cast<unsigned char>(value[2]) == 0xBF)
        value.erase(0, 3);

    while (!value.empty() && std::isspace(static_cast<unsigned char>(value.front()))) value.erase(value.begin());
    while (!value.empty() && std::isspace(static_cast<unsigned char>(value.back()))) value.pop_back();
    if (std::any_of(value.begin(), value.end(), [](unsigned char c) { return c > 0x7F; })) return {};
    return value;
}

std::wstring ToWideAscii(std::string_view value)
{
    std::wstring result;
    result.reserve(value.size());
    for (const unsigned char c : value)
    {
        if (c > 0x7F) return {};
        result.push_back(static_cast<wchar_t>(c));
    }
    return result;
}

bool ReplaceInPlace(wchar_t* destination, size_t capacity, std::wstring_view replacement)
{
    if (destination == nullptr || replacement.empty() || replacement.size() > capacity) return false;
    std::copy(replacement.begin(), replacement.end(), destination);
    std::fill(destination + replacement.size(), destination + capacity, L'\0');
    return true;
}

std::string_view GrasscutterPublicKey()
{
    return kGrasscutterPublicKey;
}
}
