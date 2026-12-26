#include "core/AppConfig.h"

#include <algorithm>
#include <fstream>
#include <system_error>

#include <nlohmann/json.hpp>

namespace adl::core {

AppConfigResult LoadAppConfig(const std::filesystem::path& path) {
    AppConfigResult result;
    std::error_code ec;
    if (!std::filesystem::exists(path, ec)) {
        return result;
    }
    std::ifstream in(path, std::ios::binary);
    const auto doc = nlohmann::json::parse(in, nullptr, false);
    if (doc.is_discarded() || !doc.is_object()) {
        result.error = "settings file is not a valid JSON object; defaults are used";
        return result;
    }
    AppConfig config;
    auto readString = [&](const char* key, std::string& out) {
        if (const auto it = doc.find(key); it != doc.end()) {
            if (!it->is_string()) {
                return false;
            }
            out = it->get<std::string>();
        }
        return true;
    };
    bool ok = readString("adbPath", config.adbPath) && readString("instance", config.instance);
    if (const auto it = doc.find("refreshIntervalMs"); it != doc.end()) {
        if (it->is_number_integer()) {
            config.refreshIntervalMs =
                static_cast<int>(std::clamp<long long>(it->get<long long>(), 1000, 60000));
        } else {
            ok = false;
        }
    }
    if (!ok) {
        result.error = "settings file has values of a wrong type; defaults are used";
        return result;
    }
    result.config = config;
    return result;
}

std::string SaveAppConfig(const AppConfig& config, const std::filesystem::path& path) {
    std::error_code ec;
    if (path.has_parent_path()) {
        std::filesystem::create_directories(path.parent_path(), ec);
    }
    auto temp = path;
    temp += ".tmp";
    {
        std::ofstream out(temp, std::ios::binary | std::ios::trunc);
        out << nlohmann::json{{"adbPath", config.adbPath},
                              {"instance", config.instance},
                              {"refreshIntervalMs", config.refreshIntervalMs}}
                   .dump(2, ' ', false, nlohmann::json::error_handler_t::replace);
        out.close();
        if (!out) {
            return "cannot write the settings file";
        }
    }
    std::filesystem::rename(temp, path, ec);
    return ec ? "cannot replace the settings file: " + ec.message() : std::string();
}

}  // namespace adl::core
