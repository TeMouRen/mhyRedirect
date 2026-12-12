#include "config.hpp"

#include <filesystem>
#include <fstream>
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

std::filesystem::path WriteConfig(std::string_view name, std::string_view text)
{
    const auto directory = std::filesystem::temp_directory_path() / "redirect40_config_tests";
    std::filesystem::create_directories(directory);
    const auto path = directory / name;
    std::ofstream output(path, std::ios::binary);
    output << text;
    return path;
}
}

int main()
{
    {
        config::Settings settings;
        std::string error;
        const auto path = WriteConfig("defaults.json", R"({"redirect_url":"http://127.0.0.1:21000"})");
        Expect(config::Load(path, settings, error), "minimal config should load");
        Expect(settings.redirectHooks, "redirect hooks should default to true");
        Expect(settings.rsaKeyPatch, "RSA patch should default to true");
        Expect(settings.whitelistDomains.size() == 2, "two whitelist domains should be built in");
        Expect(settings.redirectDomains.empty(), "redirect domains should default to empty for catch-all redirect behavior");
    }
    {
        config::Settings settings;
        std::string error;
        const auto path = WriteConfig("overrides.json", R"({
  "redirect_url":"http://127.0.0.1:21000/",
  "parameters":{"redirect_hooks":false,"rsa_key_patch":false},
  "whitelist_domains":[".Example.COM."],
  "redirect_domains":["sdk.example.com"]
})");
        Expect(config::Load(path, settings, error), "override config should load");
        Expect(settings.redirectUrl == "http://127.0.0.1:21000", "trailing slash should be removed");
        Expect(!settings.redirectHooks && !settings.rsaKeyPatch, "hook switches should parse false");
        Expect(settings.whitelistDomains.size() == 1 && settings.whitelistDomains[0] == "example.com", "whitelist should replace defaults");
        Expect(settings.redirectDomains.size() == 1 && settings.redirectDomains[0] == "sdk.example.com", "redirect domains should replace defaults");
    }
    {
        config::Settings settings;
        std::string error;
        const auto path = WriteConfig("catch_all.json", R"({
  "redirect_url":"https://127.0.0.1:21000",
  "redirect_domains":[]
})");
        Expect(config::Load(path, settings, error), "empty redirect domain override should load");
        Expect(settings.redirectDomains.empty(), "empty redirect_domains should preserve catch-all redirect behavior");
    }
    {
        config::Settings settings;
        std::string error;
        const auto path = WriteConfig("invalid.json", R"({"redirect_url":"127.0.0.1:21000"})");
        Expect(!config::Load(path, settings, error), "URL without a scheme should fail");
    }

    if (failures != 0) return 1;
    std::cout << "All 4.0 config tests passed\n";
    return 0;
}
