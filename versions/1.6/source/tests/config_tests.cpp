#include "config.hpp"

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
    const auto directory = std::filesystem::temp_directory_path() / "redirect16_config_tests";
    std::filesystem::create_directories(directory);
    const auto path = directory / name;
    std::ofstream output(path, std::ios::binary);
    output << content;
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
    Expect(config::Load(path, settings, error), "config should load");
    if (error.empty()) verify(settings);
}

void ExpectLoadFailure(std::string_view fileName, std::string_view content, std::string_view expectedError)
{
    config::Settings settings;
    std::string error;
    const auto path = WriteConfigFile(fileName, content);
    Expect(!config::Load(path, settings, error), "config should fail");
    Expect(error == expectedError, "config error should match");
}
}

int main()
{
    ExpectLoadSuccess(
        "defaults.json",
        R"({"redirect_url":"http://127.0.0.1:21000"})",
        [](const config::Settings& settings)
        {
            Expect(settings.redirectHooks, "redirect_hooks should default to true");
            Expect(!settings.win11Compatibility, "win11_compatibility should default to false");
            Expect(settings.whitelistDomains.size() == 2, "two whitelist domains should be built in");
            Expect(settings.whitelistDomains[0] == "autopatchhk.yuanshen.com", "HK autopatch should be whitelisted");
            Expect(settings.whitelistDomains[1] == "autopatchcn.yuanshen.com", "CN autopatch should be whitelisted");
            Expect(settings.redirectDomains.empty(), "all non-whitelisted domains should redirect by default");
        });

    ExpectLoadSuccess(
        "compact.json",
        R"({
  "redirect_url": "http://127.0.0.1:21000",
  "enable_console": false,
  "save_log": false,
  "parameters": { "win11_compatibility": true }
})",
        [](const config::Settings& settings)
        {
            Expect(!settings.enableConsole, "enable_console should parse false");
            Expect(!settings.saveLog, "save_log should parse false");
            Expect(settings.redirectHooks, "compact config should keep redirect hooks enabled");
            Expect(settings.win11Compatibility, "win11_compatibility should parse true");
        });

    ExpectLoadSuccess(
        "domain-overrides.json",
        R"({
  "redirect_url": "http://127.0.0.1:21000",
  "whitelist_domains": [".Example.COM."],
  "redirect_domains": ["sdk.example.com"]
})",
        [](const config::Settings& settings)
        {
            Expect(settings.whitelistDomains.size() == 1, "explicit whitelist should replace defaults");
            Expect(settings.whitelistDomains[0] == "example.com", "explicit whitelist should normalize");
            Expect(settings.redirectDomains.size() == 1, "explicit redirect list should parse");
            Expect(settings.redirectDomains[0] == "sdk.example.com", "explicit redirect domain should match");
        });

    ExpectLoadFailure(
        "invalid-win11.json",
        R"({"redirect_url":"http://127.0.0.1:21000","parameters":{"win11_compatibility":"true"}})",
        "parameters.win11_compatibility must be true or false");

    if (failures != 0)
    {
        std::cerr << failures << " config test(s) failed\n";
        return 1;
    }
    std::cout << "All 1.6 config tests passed\n";
    return 0;
}
