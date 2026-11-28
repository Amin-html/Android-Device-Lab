#pragma once
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace adl::diagnostics {

struct InstalledApp {
    std::string package;
    std::string label;
    std::string versionName;
    std::string activity;
};

struct AppCacheResult {
    std::optional<std::vector<InstalledApp>> apps;
    std::string error;
    bool Ok() const { return apps.has_value(); }
};

// Кэш приложений BlueStacks (Engine\<instance>\AppCache\AppCache.json).
// Записи без корректного имени пакета пропускаются.
AppCacheResult ParseAppCache(std::string_view json);
AppCacheResult LoadAppCache(const std::filesystem::path& path);

}  // namespace adl::diagnostics