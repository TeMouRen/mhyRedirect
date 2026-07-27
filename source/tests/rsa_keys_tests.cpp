#include "rsa_keys.hpp"

#include <array>
#include <iostream>

namespace
{
int failures = 0;

void Expect(bool condition, const char* message)
{
    if (condition) return;
    ++failures;
    std::cerr << "FAIL: " << message << '\n';
}
}

int main()
{
    Expect(rsa_keys::Classify(L"plain text") == rsa_keys::Kind::None, "plain text should not be an RSA key");
    Expect(
        rsa_keys::Classify(L"<RSAKeyValue><Modulus>x</Modulus></RSAKeyValue>") == rsa_keys::Kind::Public,
        "public XML should be classified");
    Expect(
        rsa_keys::Classify(L"<RSAKeyValue><InverseQ>x</InverseQ></RSAKeyValue>") == rsa_keys::Kind::Private,
        "private XML should be classified");
    Expect(
        rsa_keys::Classify(rsa_keys::ToWideAscii(rsa_keys::GrasscutterPublicKey())) == rsa_keys::Kind::Public,
        "embedded Grasscutter key should be public RSA XML");

    std::array<wchar_t, 16> destination {};
    std::fill(destination.begin(), destination.end(), L'x');
    Expect(
        rsa_keys::ReplaceInPlace(destination.data(), destination.size(), L"abc"),
        "shorter key should be accepted");
    Expect(
        destination[0] == L'a' && destination[1] == L'b' && destination[2] == L'c',
        "shorter replacement should be copied");
    Expect(
        destination[3] == L'\0' && destination[15] == L'\0',
        "shorter replacement should clear the remaining buffer");

    std::fill(destination.begin(), destination.end(), L'x');
    Expect(
        rsa_keys::ReplaceInPlace(destination.data(), destination.size(), L"abcdefghijklmnop"),
        "equal-length key should be accepted");
    Expect(destination[0] == L'a' && destination[15] == L'p', "equal-length replacement should be copied");
    Expect(!rsa_keys::ReplaceInPlace(destination.data(), 2, L"abc"), "longer key should be rejected");

    if (failures != 0) return 1;
    std::cout << "All 4.0 RSA key tests passed\n";
    return 0;
}
