#pragma once
#include <filesystem>
#include <string>

namespace adl::core {

// Настройки самого приложения (config/settings.json). Не относятся к файлам BlueStacks.
struct AppConfig {
    std::string adbPath;            // UTF-8; пусто = автоматический поиск
    std::string instance;           // последний выбранный инстанс
    int refreshIntervalMs = 2000;   // 1000..60000
};

struct AppConfigResult {
    AppConfig config;   // при ошибке содержит значения по умолчанию
    std::string error;  // пусто, если файл прочитан или его ещё нет
};

AppConfigResult LoadAppConfig(const std::filesystem::path& path);

// Пишет во временный файл и переименовывает. Возвращает пустую строку при успехе.
std::string SaveAppConfig(const AppConfig& config, const std::filesystem::path& path);

}  // namespace adl::core
