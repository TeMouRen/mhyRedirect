#pragma once

#include <filesystem>
#include <cstdint>
#include <string>
#include <vector>

namespace config
{
struct Settings
{
    std::string redirectUrl;
    bool enableConsole = true;
    bool saveLog = true;
    bool redirectHooks = true;
    bool rsaKeyPatch = true;
    bool rsaSdkEncrypt = true;
    bool rsaFromXmlString = true;
    bool win11Compatibility = false;
    uint32_t rsaInstallDelayMs = 6000;
    std::vector<std::string> whitelistDomains {
        "autopatchhk.yuanshen.com",
        "autopatchcn.yuanshen.com"
    };
    std::vector<std::string> redirectDomains {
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

    bool AnyRsaHookEnabled() const
    {
        return rsaKeyPatch && (rsaSdkEncrypt || rsaFromXmlString);
    }
};

bool Load(const std::filesystem::path& path, Settings& settings, std::string& error);
}
