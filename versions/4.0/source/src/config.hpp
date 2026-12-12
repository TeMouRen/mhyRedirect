#pragma once

#include <filesystem>
#include <string>
#include <vector>

namespace config
{
struct Settings
{
    std::string redirectUrl;
    bool enableConsole = false;
    bool saveLog = true;
    bool redirectHooks = true;
    bool rsaKeyPatch = true;
    std::vector<std::string> whitelistDomains {
        "autopatchhk.yuanshen.com",
        "autopatchcn.yuanshen.com"
    };
    std::vector<std::string> redirectDomains;
};

bool Load(const std::filesystem::path& path, Settings& settings, std::string& error);
}
