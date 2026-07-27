#include "config.hpp"
#include "json.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <fstream>
#include <iterator>
#include <limits>

namespace
{
constexpr uint32_t kMaximumRsaInstallDelayMs = 60000;

std::string Lowercase(std::string value)
{
    std::transform(value.begin(), value.end(), value.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return value;
}

bool ReadStringArray(const mini_json::Value* value, std::vector<std::string>& output, std::string& error)
{
    if (value == nullptr) return true;
    if (value->type() != mini_json::Value::Type::Array)
    {
        error = "domain list must be a JSON array";
        return false;
    }
    output.clear();
    for (const auto& item : value->array())
    {
        if (item.type() != mini_json::Value::Type::String)
        {
            error = "domain list items must be strings";
            return false;
        }
        std::string domain = Lowercase(item.string());
        while (!domain.empty() && domain.front() == '.') domain.erase(domain.begin());
        while (!domain.empty() && domain.back() == '.') domain.pop_back();
        if (!domain.empty()) output.push_back(std::move(domain));
    }
    return true;
}

bool ReadNonNegativeUInt32(
    const mini_json::Value* value,
    const char* fieldName,
    uint32_t& output,
    std::string& error)
{
    if (value == nullptr) return true;
    if (value->type() != mini_json::Value::Type::Number)
    {
        error = std::string(fieldName) + " must be an integer between 0 and 60000";
        return false;
    }
    const double number = value->number();
    if (!std::isfinite(number) || number < 0.0 || std::floor(number) != number
        || number > static_cast<double>(kMaximumRsaInstallDelayMs))
    {
        error = std::string(fieldName) + " must be an integer between 0 and 60000";
        return false;
    }
    output = static_cast<uint32_t>(number);
    return true;
}
}

namespace config
{
bool Load(const std::filesystem::path& path, Settings& settings, std::string& error)
{
    std::ifstream input(path, std::ios::binary);
    if (!input)
    {
        error = "cannot open config.json";
        return false;
    }
    std::string text((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
    if (text.size() >= 3 && static_cast<unsigned char>(text[0]) == 0xEF && static_cast<unsigned char>(text[1]) == 0xBB && static_cast<unsigned char>(text[2]) == 0xBF)
        text.erase(0, 3);

    mini_json::Value root;
    if (!mini_json::Parse(text, root, error)) return false;
    if (root.type() != mini_json::Value::Type::Object)
    {
        error = "config root must be a JSON object";
        return false;
    }

    const auto* redirectUrl = root.get("redirect_url");
    if (redirectUrl == nullptr || redirectUrl->type() != mini_json::Value::Type::String)
    {
        error = "redirect_url must be a string";
        return false;
    }
    settings.redirectUrl = redirectUrl->string();
    while (settings.redirectUrl.size() > 8 && settings.redirectUrl.back() == '/') settings.redirectUrl.pop_back();
    if (!settings.redirectUrl.starts_with("http://") && !settings.redirectUrl.starts_with("https://"))
    {
        error = "redirect_url must start with http:// or https://";
        return false;
    }

    if (const auto* console = root.get("enable_console"))
    {
        if (console->type() != mini_json::Value::Type::Boolean)
        {
            error = "enable_console must be true or false";
            return false;
        }
        settings.enableConsole = console->boolean();
    }

    if (const auto* saveLog = root.get("save_log"))
    {
        if (saveLog->type() != mini_json::Value::Type::Boolean)
        {
            error = "save_log must be true or false";
            return false;
        }
        settings.saveLog = saveLog->boolean();
    }

    if (const auto* parameters = root.get("parameters"))
    {
        if (parameters->type() != mini_json::Value::Type::Object)
        {
            error = "parameters must be a JSON object";
            return false;
        }
        if (const auto* redirectHooks = parameters->get("redirect_hooks"))
        {
            if (redirectHooks->type() != mini_json::Value::Type::Boolean)
            {
                error = "parameters.redirect_hooks must be true or false";
                return false;
            }
            settings.redirectHooks = redirectHooks->boolean();
        }
        if (const auto* rsaKeyPatch = parameters->get("rsa_key_patch"))
        {
            if (rsaKeyPatch->type() != mini_json::Value::Type::Boolean)
            {
                error = "parameters.rsa_key_patch must be true or false";
                return false;
            }
            settings.rsaKeyPatch = rsaKeyPatch->boolean();
        }
        if (const auto* rsaSdkEncrypt = parameters->get("rsa_sdk_encrypt"))
        {
            if (rsaSdkEncrypt->type() != mini_json::Value::Type::Boolean)
            {
                error = "parameters.rsa_sdk_encrypt must be true or false";
                return false;
            }
            settings.rsaSdkEncrypt = rsaSdkEncrypt->boolean();
        }
        if (const auto* rsaFromXmlString = parameters->get("rsa_from_xml_string"))
        {
            if (rsaFromXmlString->type() != mini_json::Value::Type::Boolean)
            {
                error = "parameters.rsa_from_xml_string must be true or false";
                return false;
            }
            settings.rsaFromXmlString = rsaFromXmlString->boolean();
        }
        if (const auto* win11Compatibility = parameters->get("win11_compatibility"))
        {
            if (win11Compatibility->type() != mini_json::Value::Type::Boolean)
            {
                error = "parameters.win11_compatibility must be true or false";
                return false;
            }
            settings.win11Compatibility = win11Compatibility->boolean();
        }
        if (!ReadNonNegativeUInt32(
                parameters->get("rsa_install_delay_ms"),
                "parameters.rsa_install_delay_ms",
                settings.rsaInstallDelayMs,
                error))
            return false;
    }

    if (!ReadStringArray(root.get("whitelist_domains"), settings.whitelistDomains, error)) return false;
    if (!ReadStringArray(root.get("redirect_domains"), settings.redirectDomains, error)) return false;
    return true;
}
}
