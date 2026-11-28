#include "diagnostics/AppCache.h"

#include <cstdint>
#include <fstream>
#include <iterator>
#include <nlohmann/json.hpp>
#include <system_error>
#include <utility>

#include "adb/Validation.h"

namespace adl::diagnostics {
namespace {

std::string GetString(const nlohmann::json& object, const char* key) {
    const auto it = object.find(key);
    if (it == object.end() || !it->is_string()) {
        return {};
    }
    return it->get<std::string>();
}

}  // namespace

AppCacheResult ParseAppCache(std::string_view text) {
    AppCacheResult result;
    if (text.size() >= 3 && static_cast<unsigned char>(text[0]) == 0xEF &&
        static_cast<unsigned char>(text[1]) == 0xBB && static_cast<unsigned char>(text[2]) == 0xBF) {
        text.remove_prefix(3);  // UTF-8 BOM
    }
    const auto doc = nlohmann::json::parse(text.begin(), text.end(), nullptr, false);
    if (doc.is_discarded()) {
        result.error = "AppCache is not valid JSON";
        return result;
    }
    if (!doc.is_array()) {
        result.error = "AppCache has an unexpected structure (array expected)";
        return result;
    }
    std::vector<InstalledApp> apps;
    for (const auto& entry : doc) {
        if (!entry.is_object()) {
            continue;
        }
        InstalledApp app;
        app.package = GetString(entry, "package");
        if (!adb::IsValidPackageName(app.package)) {
            continue;
        }
        app.label = GetString(entry, "appLabel");
        app.versionName = GetString(entry, "versionName");
        app.activity = GetString(entry, "activity");
        apps.push_back(std::move(app));
    }
    result.apps = std::move(apps);
    return result;
}

AppCacheResult LoadAppCache(const std::filesystem::path& path) {
    constexpr std::uintmax_t kMaxSize = 16 * 1024 * 1024;
    AppCacheResult result;
    std::error_code ec;
    const auto size = std::filesystem::file_size(path, ec);
    if (ec) {
        result.error = "cannot read " + path.string() + ": " + ec.message();
        return result;
    }
    if (size > kMaxSize) {
        result.error = "AppCache file is unexpectedly large";
        return result;
    }
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        result.error = "cannot open " + path.string();
        return result;
    }
    const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    return ParseAppCache(text);
}

}  // namespace adl::diagnostics