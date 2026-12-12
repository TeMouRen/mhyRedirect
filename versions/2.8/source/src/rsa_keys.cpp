#include "rsa_keys.hpp"

#include <array>
#include <cctype>
#include <type_traits>

namespace
{
constexpr std::string_view kOriginalAuthModulus =
    "w73pHTzBzdwGIZv75LSU/mCa+3COQ3LDSqnbMeQ2V9IA7lhbiI83cAbrayGDzZkSdRvMmwyBe6A1tnhKZubDGy/c7PRMVwnb6q5+"
    "dahC26o9F8bTEyKWghxUiOdD3z6UxVfV7f4ZslcKJKDlxZQBIAp/kAoBrOdmxaGDLcovsRE=";
constexpr std::string_view kOriginalSigningModulus =
    "wt/Z98o8gbw94la07B1/ApVCuHWHGI7Pd8FPF3PvNYf1oTYwgRczQBfPqHfXyttRRP44mqG4tfrz2zO8gXENRSyDXtzu7dQGh3hu1t87"
    "TpPbiYcQ+ZHK58v6dy1jo30TTK64sRnjxJfWrKYDxSBxBzDbKClzqlY0J/4mVjKFxk7qS0HvoYydlRnhvJVOMdjt/SV6wyHRY66FvOvdk6"
    "BVLom3K0WBHNcFE6ChA3GQcR+xyX1Z058AviFrx6KS45mqRujUC5vZXuwbvgrICgEVlfOScHFnrTlFX8ysM4C1bSb8Icy3V8XSb7LjCmXBe"
    "B7TUpW2vjhKlzgZeWwNu1DaEw==";

constexpr std::string_view kDefaultAuthModulus =
    "yytg/H9lz7Lm0XcA8LMqIyXPVNApYTcSepT4VDLB4qqqFC3s/Huv8vN7zA/P4uoREIu8KMenADFk7uwrZSxoMWwJgn6A7sbAt1cqAaUXB"
    "9J4NzhL0x3AFTiHEQbw86hRvm2VGkbA5sWnr0NZw8SGBBY+EODwNIt51GdBA7eoUQU=";
constexpr std::string_view kDefaultSigningModulus =
    "AMW28dptX3h8q0O4z/vJrQxf6cmC6yVilgHRL98GazrYzmc3ixj87JpHIJ3IKEYV+HU/tYrUjEfY/ZtPzsLB9lKBelN9i8QjkFkA9QDICG"
    "YwJCXibxU67Z/HzENe9NQpG2i01SI0TJU8PJDV7zQPwPVGraIg5ouExRupq8UymaSHEyJ7zxKZCtgO0LKdROLJBSvI5srMu7kYTGmB7T07A"
    "b8T9M595YSgd1vh06qZ3nsF1h4wg3y+zW28vdY28+RCj2V1i7oVyL0dQruLYq7qK8FycZl2j9R0GaJ8rRAjVP1Dsz+hjS3atHhQxOG9OF"
    "o6d/euedRvfWIhT9p6h1SeTjE=";

constexpr std::string_view kDefaultAuthPublicKey =
    "<RSAKeyValue><Modulus>yytg/H9lz7Lm0XcA8LMqIyXPVNApYTcSepT4VDLB4qqqFC3s/Huv8vN7zA/P4uoREIu8KMenADFk7uwrZSxoMWwJgn6A7sbAt1cqAaUXB"
    "9J4NzhL0x3AFTiHEQbw86hRvm2VGkbA5sWnr0NZw8SGBBY+EODwNIt51GdBA7eoUQU=</Modulus><Exponent>AQAB</Exponent></RSAKeyValue>";
constexpr std::string_view kDefaultSigningPublicKey =
    "<RSAKeyValue><Modulus>AMW28dptX3h8q0O4z/vJrQxf6cmC6yVilgHRL98GazrYzmc3ixj87JpHIJ3IKEYV+HU/tYrUjEfY/ZtPzsLB9lKBelN9i8QjkFkA9QDICG"
    "YwJCXibxU67Z/HzENe9NQpG2i01SI0TJU8PJDV7zQPwPVGraIg5ouExRupq8UymaSHEyJ7zxKZCtgO0LKdROLJBSvI5srMu7kYTGmB7T07A"
    "b8T9M595YSgd1vh06qZ3nsF1h4wg3y+zW28vdY28+RCj2V1i7oVyL0dQruLYq7qK8FycZl2j9R0GaJ8rRAjVP1Dsz+hjS3atHhQxOG9OF"
    "o6d/euedRvfWIhT9p6h1SeTjE=</Modulus><Exponent>AQAB</Exponent></RSAKeyValue>";

template <typename Char>
using View = std::basic_string_view<Char>;

template <typename Char>
using String = std::basic_string<Char>;

template <typename Char>
constexpr View<Char> Tag(const char* narrow, const wchar_t* wide)
{
    if constexpr (std::is_same_v<Char, char>) return narrow;
    else return wide;
}

template <typename Char>
View<Char> Trim(View<Char> value)
{
    const auto isWhitespace = [](Char c)
    {
        return c == static_cast<Char>(' ') || c == static_cast<Char>('\t')
            || c == static_cast<Char>('\r') || c == static_cast<Char>('\n');
    };
    while (!value.empty() && isWhitespace(value.front())) value.remove_prefix(1);
    while (!value.empty() && isWhitespace(value.back())) value.remove_suffix(1);
    return value;
}

template <typename Char>
bool IsBase64(View<Char> value)
{
    value = Trim(value);
    if (value.empty() || value.size() % 4 != 0) return false;

    size_t padding = 0;
    for (size_t index = 0; index < value.size(); ++index)
    {
        const Char c = value[index];
        if (c == static_cast<Char>('='))
        {
            ++padding;
            if (index < value.size() - 2 || padding > 2) return false;
            continue;
        }
        const bool alphaNumeric =
            (c >= static_cast<Char>('A') && c <= static_cast<Char>('Z'))
            || (c >= static_cast<Char>('a') && c <= static_cast<Char>('z'))
            || (c >= static_cast<Char>('0') && c <= static_cast<Char>('9'));
        if (padding != 0 || (!alphaNumeric && c != static_cast<Char>('+') && c != static_cast<Char>('/')))
            return false;
    }
    return true;
}

template <typename Char>
bool FindElement(
    View<Char> xml,
    View<Char> openingTag,
    View<Char> closingTag,
    size_t& valueStart,
    size_t& valueEnd)
{
    const size_t opening = xml.find(openingTag);
    if (opening == View<Char>::npos) return false;
    valueStart = opening + openingTag.size();
    valueEnd = xml.find(closingTag, valueStart);
    return valueEnd != View<Char>::npos && valueEnd >= valueStart;
}

template <typename Char>
bool HasPrivateComponent(View<Char> xml)
{
    constexpr std::array<const char*, 8> narrowTags = {
        "<P>", "<Q>", "<DP>", "<DQ>", "<InverseQ>", "<D>", "<Prime1>", "<Prime2>"};
    constexpr std::array<const wchar_t*, 8> wideTags = {
        L"<P>", L"<Q>", L"<DP>", L"<DQ>", L"<InverseQ>", L"<D>", L"<Prime1>", L"<Prime2>"};
    for (size_t index = 0; index < narrowTags.size(); ++index)
    {
        const View<Char> tag = Tag<Char>(narrowTags[index], wideTags[index]);
        if (xml.find(tag) != View<Char>::npos) return true;
    }
    return false;
}

template <typename Char>
bool TryGetPublicModulusImpl(View<Char> xml, String<Char>& modulus)
{
    xml = Trim(xml);
    const View<Char> rootOpen = Tag<Char>("<RSAKeyValue>", L"<RSAKeyValue>");
    const View<Char> rootClose = Tag<Char>("</RSAKeyValue>", L"</RSAKeyValue>");
    if (!xml.starts_with(rootOpen) || !xml.ends_with(rootClose) || HasPrivateComponent(xml)) return false;

    size_t modulusStart = 0;
    size_t modulusEnd = 0;
    size_t exponentStart = 0;
    size_t exponentEnd = 0;
    if (!FindElement(
            xml,
            Tag<Char>("<Modulus>", L"<Modulus>"),
            Tag<Char>("</Modulus>", L"</Modulus>"),
            modulusStart,
            modulusEnd)
        || !FindElement(
            xml,
            Tag<Char>("<Exponent>", L"<Exponent>"),
            Tag<Char>("</Exponent>", L"</Exponent>"),
            exponentStart,
            exponentEnd))
        return false;

    const View<Char> modulusValue = Trim(xml.substr(modulusStart, modulusEnd - modulusStart));
    const View<Char> exponentValue = Trim(xml.substr(exponentStart, exponentEnd - exponentStart));
    if (!IsBase64(modulusValue) || !IsBase64(exponentValue)) return false;
    modulus.assign(modulusValue);
    return true;
}

std::wstring Widen(std::string_view value)
{
    return std::wstring(value.begin(), value.end());
}
}

namespace rsa_keys
{
const char* RoleName(KeyRole role)
{
    switch (role)
    {
    case KeyRole::Auth: return "auth";
    case KeyRole::Signing: return "signing";
    default: return "unknown";
    }
}

std::string_view DefaultAuthPublicKeyXml()
{
    return kDefaultAuthPublicKey;
}

std::string_view DefaultSigningPublicKeyXml()
{
    return kDefaultSigningPublicKey;
}

bool IsPublicKeyXml(std::string_view xml)
{
    std::string modulus;
    return TryGetPublicModulusImpl(xml, modulus);
}

bool TryGetPublicModulus(std::string_view xml, std::string& modulus)
{
    return TryGetPublicModulusImpl(xml, modulus);
}

bool TryGetPublicModulus(std::wstring_view xml, std::wstring& modulus)
{
    return TryGetPublicModulusImpl(xml, modulus);
}

KeyRole ClassifyOriginalKey(std::wstring_view xml)
{
    std::wstring modulus;
    if (!TryGetPublicModulus(xml, modulus)) return KeyRole::None;
    if (modulus == Widen(kOriginalAuthModulus)) return KeyRole::Auth;
    if (modulus == Widen(kOriginalSigningModulus)) return KeyRole::Signing;
    return KeyRole::None;
}

bool RewritePublicKey(
    std::wstring_view xml,
    std::wstring_view replacementModulus,
    std::wstring& rewritten)
{
    std::wstring currentModulus;
    if (!TryGetPublicModulus(xml, currentModulus) || !IsBase64(replacementModulus)) return false;

    size_t valueStart = 0;
    size_t valueEnd = 0;
    if (!FindElement(
            xml,
            std::wstring_view(L"<Modulus>"),
            std::wstring_view(L"</Modulus>"),
            valueStart,
            valueEnd))
        return false;

    rewritten.assign(xml.substr(0, valueStart));
    rewritten.append(replacementModulus);
    rewritten.append(xml.substr(valueEnd));
    return true;
}
}
