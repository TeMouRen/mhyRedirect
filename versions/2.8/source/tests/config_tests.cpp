#include "config.hpp"

#include <algorithm>
#include <filesystem>
#include <functional>
#include <fstream>
#include <iostream>
#include <string>

namespace
{
int failures = 0;

void Expect(bool condition, const char* message)
{
    if (condition) return;
    ++failures;
    std::cerr << "FAIL: " << message << '\n';
}

std::filesystem::path WriteConfigFile(std::string_view name, std::string_view content)
{
    const auto directory = std::filesystem::temp_directory_path() / "redirect28_config_tests";
    std::filesystem::create_directories(directory);
    const auto path = directory / name;
    std::ofstream output(path, std::ios::binary);
    output << content;
    output.close();
    return path;
}

void ExpectLoadSuccess(
    std::string_view fileName,
    std::string_view content,
    const std::function<void(const config::Settings&)>& verify)
{
    config::Settings settings;
    std::string error;
    const auto path = WriteConfigFile(fileName, content);
    const std::string loadMessage = "config should load: " + std::string(fileName);
    Expect(config::Load(path, settings, error), loadMessage.c_str());
    if (!error.empty())
    {
        const std::string errorMessage = "config load should not set error: " + std::string(fileName);
        Expect(false, errorMessage.c_str());
    }
    if (error.empty()) verify(settings);
}

void ExpectLoadFailure(std::string_view fileName, std::string_view content, std::string_view expectedError)
{
    config::Settings settings;
    std::string error;
    const auto path = WriteConfigFile(fileName, content);
    const std::string loadMessage = "config should fail: " + std::string(fileName);
    Expect(!config::Load(path, settings, error), loadMessage.c_str());
    if (error != expectedError)
    {
        ++failures;
        std::cerr << "FAIL: expected error '" << expectedError << "' but got '" << error
                  << "' for " << fileName << '\n';
    }
}
}

int main()
{
    ExpectLoadSuccess(
        "defaults.json",
        R"({
  "redirect_url": "http://127.0.0.1:21000"
})",
        [](const config::Settings& settings)
        {
            Expect(settings.redirectHooks, "redirect_hooks should default to true");
            Expect(settings.rsaKeyPatch, "rsa_key_patch should default to true");
            Expect(settings.rsaSdkEncrypt, "rsa_sdk_encrypt should default to true");
            Expect(settings.rsaFromXmlString, "rsa_from_xml_string should default to true");
            Expect(!settings.win11Compatibility, "win11_compatibility should default to false");
            Expect(settings.rsaInstallDelayMs == 6000, "rsa_install_delay_ms should default to 6000");
            Expect(settings.whitelistDomains.size() == 2, "two whitelist domains should be built in");
            constexpr const char* requiredDomains[] {
                "dispatchcnglobal.yuanshen.com",
                "hk4e-sdk.mihoyo.com",
                "gameapi-account.mihoyo.com",
                "hk4e-sdk-static.mihoyo.com",
                "sdk-static.mihoyo.com",
                "api-account.mihoyo.com",
                "dispatchosglobal.yuanshen.com",
                "hk4e-sdk-os.hoyoverse.com",
                "hk4e-sdk-os-static.hoyoverse.com",
                "sdk-os-static.hoyoverse.com",
                "api-account-os.hoyoverse.com",
                "hk4e-sdk-os.mihoyo.com",
                "hk4e-sdk-os-static.mihoyo.com",
                "sdk-os-static.mihoyo.com",
                "api-account-os.mihoyo.com"
            };
            for (const auto* domain : requiredDomains)
            {
                const std::string message = "default redirect list should contain " + std::string(domain);
                Expect(
                    std::find(settings.redirectDomains.begin(), settings.redirectDomains.end(), domain)
                        != settings.redirectDomains.end(),
                    message.c_str());
            }
        });

    ExpectLoadSuccess(
        "domain-overrides.json",
        R"({
  "redirect_url": "http://127.0.0.1:21000",
  "whitelist_domains": ["example.com"],
  "redirect_domains": ["sdk.example.com"]
})",
        [](const config::Settings& settings)
        {
            Expect(settings.whitelistDomains.size() == 1, "explicit whitelist should replace defaults");
            Expect(settings.whitelistDomains[0] == "example.com", "explicit whitelist should parse");
            Expect(settings.redirectDomains.size() == 1, "explicit redirect list should replace defaults");
            Expect(settings.redirectDomains[0] == "sdk.example.com", "explicit redirect list should parse");
        });

    ExpectLoadSuccess(
        "empty-domain-overrides.json",
        R"({
  "redirect_url": "http://127.0.0.1:21000",
  "whitelist_domains": [],
  "redirect_domains": []
})",
        [](const config::Settings& settings)
        {
            Expect(settings.whitelistDomains.empty(), "explicit empty whitelist should replace defaults");
            Expect(settings.redirectDomains.empty(), "explicit empty redirect list should replace defaults");
        });

    ExpectLoadSuccess(
        "new-fields.json",
        R"({
  "redirect_url": "http://127.0.0.1:21000",
  "parameters": {
    "rsa_key_patch": true,
    "rsa_sdk_encrypt": false,
    "rsa_from_xml_string": true,
    "rsa_install_delay_ms": 6000
  }
})",
        [](const config::Settings& settings)
        {
            Expect(!settings.rsaSdkEncrypt, "rsa_sdk_encrypt should parse false");
            Expect(settings.rsaFromXmlString, "rsa_from_xml_string should parse true");
            Expect(settings.rsaInstallDelayMs == 6000, "rsa_install_delay_ms should parse 6000");
        });

    ExpectLoadSuccess(
        "win11-field.json",
        R"({
  "redirect_url": "http://127.0.0.1:21000",
  "parameters": {
    "win11_compatibility": true,
    "rsa_install_delay_ms": 250
  }
})",
        [](const config::Settings& settings)
        {
            Expect(settings.win11Compatibility, "win11_compatibility should parse true");
            Expect(settings.rsaInstallDelayMs == 250, "rsa_install_delay_ms should still parse with compatibility enabled");
        });

    ExpectLoadFailure(
        "invalid-win11-field.json",
        R"({
  "redirect_url": "http://127.0.0.1:21000",
  "parameters": { "win11_compatibility": "true" }
})",
        "parameters.win11_compatibility must be true or false");

    constexpr std::string_view kDelayError =
        "parameters.rsa_install_delay_ms must be an integer between 0 and 60000";

    ExpectLoadFailure(
        "negative-delay.json",
        R"({
  "redirect_url": "http://127.0.0.1:21000",
  "parameters": { "rsa_install_delay_ms": -1 }
})",
        kDelayError);

    ExpectLoadFailure(
        "decimal-delay.json",
        R"({
  "redirect_url": "http://127.0.0.1:21000",
  "parameters": { "rsa_install_delay_ms": 1.5 }
})",
        kDelayError);

    ExpectLoadFailure(
        "too-large-delay.json",
        R"({
  "redirect_url": "http://127.0.0.1:21000",
  "parameters": { "rsa_install_delay_ms": 60001 }
})",
        kDelayError);

    if (failures != 0)
    {
        std::cerr << failures << " config test(s) failed\n";
        return 1;
    }
    std::cout << "All config tests passed\n";
    return 0;
}
