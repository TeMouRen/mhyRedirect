#include "rsa_keys.hpp"

#include <iostream>
#include <string>
#include <string_view>

namespace
{
constexpr std::wstring_view kOriginalAuthModulus =
    L"w73pHTzBzdwGIZv75LSU/mCa+3COQ3LDSqnbMeQ2V9IA7lhbiI83cAbrayGDzZkSdRvMmwyBe6A1tnhKZubDGy/c7PRMVwnb6q5+"
    L"dahC26o9F8bTEyKWghxUiOdD3z6UxVfV7f4ZslcKJKDlxZQBIAp/kAoBrOdmxaGDLcovsRE=";
constexpr std::wstring_view kOriginalSigningModulus =
    L"wt/Z98o8gbw94la07B1/ApVCuHWHGI7Pd8FPF3PvNYf1oTYwgRczQBfPqHfXyttRRP44mqG4tfrz2zO8gXENRSyDXtzu7dQGh3hu1t87"
    L"TpPbiYcQ+ZHK58v6dy1jo30TTK64sRnjxJfWrKYDxSBxBzDbKClzqlY0J/4mVjKFxk7qS0HvoYydlRnhvJVOMdjt/SV6wyHRY66FvOvdk6"
    L"BVLom3K0WBHNcFE6ChA3GQcR+xyX1Z058AviFrx6KS45mqRujUC5vZXuwbvgrICgEVlfOScHFnrTlFX8ysM4C1bSb8Icy3V8XSb7LjCmXBe"
    L"B7TUpW2vjhKlzgZeWwNu1DaEw==";
constexpr std::string_view kExpectedGrasscutterAuthModulus =
    "yytg/H9lz7Lm0XcA8LMqIyXPVNApYTcSepT4VDLB4qqqFC3s/Huv8vN7zA/P4uoREIu8KMenADFk7uwrZSxoMWwJgn6A7sbAt1cqAaUXB"
    "9J4NzhL0x3AFTiHEQbw86hRvm2VGkbA5sWnr0NZw8SGBBY+EODwNIt51GdBA7eoUQU=";
constexpr std::string_view kExpectedGrasscutterSigningModulus =
    "AMW28dptX3h8q0O4z/vJrQxf6cmC6yVilgHRL98GazrYzmc3ixj87JpHIJ3IKEYV+HU/tYrUjEfY/ZtPzsLB9lKBelN9i8QjkFkA9QDICG"
    "YwJCXibxU67Z/HzENe9NQpG2i01SI0TJU8PJDV7zQPwPVGraIg5ouExRupq8UymaSHEyJ7zxKZCtgO0LKdROLJBSvI5srMu7kYTGmB7T07A"
    "b8T9M595YSgd1vh06qZ3nsF1h4wg3y+zW28vdY28+RCj2V1i7oVyL0dQruLYq7qK8FycZl2j9R0GaJ8rRAjVP1Dsz+hjS3atHhQxOG9OF"
    "o6d/euedRvfWIhT9p6h1SeTjE=";

int failures = 0;

void Expect(bool condition, const char* message)
{
    if (condition) return;
    ++failures;
    std::cerr << "FAIL: " << message << '\n';
}

std::wstring PublicXml(std::wstring_view modulus, bool exponentFirst = false)
{
    if (exponentFirst)
    {
        return L"<RSAKeyValue>\r\n  <Exponent>AQAB</Exponent>\r\n  <Modulus>"
            + std::wstring(modulus) + L"</Modulus>\r\n</RSAKeyValue>";
    }
    return L"<RSAKeyValue><Modulus>" + std::wstring(modulus)
        + L"</Modulus><Exponent>AQAB</Exponent></RSAKeyValue>";
}

std::wstring Widen(std::string_view value)
{
    return std::wstring(value.begin(), value.end());
}
}

int main()
{
    const std::wstring authXml = PublicXml(kOriginalAuthModulus, true);
    const std::wstring signingXml = PublicXml(kOriginalSigningModulus);
    const std::wstring unrelatedXml = PublicXml(L"QUJDRA==");

    Expect(
        rsa_keys::ClassifyOriginalKey(authXml) == rsa_keys::KeyRole::Auth,
        "formatted original auth key must classify as auth");
    Expect(
        rsa_keys::ClassifyOriginalKey(signingXml) == rsa_keys::KeyRole::Signing,
        "original signing key must classify as signing");
    Expect(
        rsa_keys::ClassifyOriginalKey(unrelatedXml) == rsa_keys::KeyRole::None,
        "an unrelated public key must not classify");

    std::string authReplacementNarrow;
    std::string signingReplacementNarrow;
    Expect(
        rsa_keys::TryGetPublicModulus(rsa_keys::DefaultAuthPublicKeyXml(), authReplacementNarrow),
        "embedded auth key must parse");
    Expect(
        rsa_keys::TryGetPublicModulus(rsa_keys::DefaultSigningPublicKeyXml(), signingReplacementNarrow),
        "embedded signing key must parse");
    Expect(
        authReplacementNarrow == kExpectedGrasscutterAuthModulus,
        "embedded auth modulus must exactly match the observed patched 2.8 metadata value");
    Expect(
        signingReplacementNarrow == kExpectedGrasscutterSigningModulus,
        "embedded signing modulus must exactly match the observed patched 2.8 metadata value");

    const std::wstring authReplacement = Widen(authReplacementNarrow);
    const std::wstring signingReplacement = Widen(signingReplacementNarrow);
    std::wstring rewritten;
    Expect(
        rsa_keys::RewritePublicKey(authXml, authReplacement, rewritten),
        "auth key rewrite must succeed");
    std::wstring rewrittenModulus;
    Expect(
        rsa_keys::TryGetPublicModulus(rewritten, rewrittenModulus)
            && rewrittenModulus == authReplacement,
        "auth rewrite must use the embedded Grasscutter auth modulus");
    Expect(
        rewritten.find(L"<Exponent>AQAB</Exponent>") < rewritten.find(L"<Modulus>"),
        "auth rewrite must preserve the source element order");

    Expect(
        rsa_keys::RewritePublicKey(signingXml, signingReplacement, rewritten),
        "signing key rewrite must succeed");
    Expect(
        rsa_keys::TryGetPublicModulus(rewritten, rewrittenModulus)
            && rewrittenModulus == signingReplacement,
        "signing rewrite must use the embedded Grasscutter SigningKey modulus");

    const std::wstring patchedAuthXml = PublicXml(authReplacement);
    const std::wstring patchedSigningXml = PublicXml(signingReplacement);
    Expect(
        rsa_keys::ClassifyOriginalKey(patchedAuthXml) == rsa_keys::KeyRole::None,
        "already patched auth key must not be rewritten again");
    Expect(
        rsa_keys::ClassifyOriginalKey(patchedSigningXml) == rsa_keys::KeyRole::None,
        "already patched signing key must not be rewritten again");

    const std::string privateXml =
        "<RSAKeyValue><Modulus>QUJDRA==</Modulus><Exponent>AQAB</Exponent><D>QUJDRA==</D></RSAKeyValue>";
    Expect(!rsa_keys::IsPublicKeyXml(privateXml), "private RSA XML must be rejected as a public override");
    Expect(!rsa_keys::IsPublicKeyXml("<RSAKeyValue><Modulus>bad</Modulus></RSAKeyValue>"),
        "malformed RSA XML must be rejected");

    if (failures != 0)
    {
        std::cerr << failures << " RSA key test(s) failed\n";
        return 1;
    }
    std::cout << "All 2.8 dual RSA key tests passed\n";
    return 0;
}
