#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "settings/BluestacksConf.h"

namespace adl::settings {

struct EmulatorSettings {
    std::optional<int> width;
    std::optional<int> height;
    std::optional<int> dpi;
    std::optional<int> cpus;
    std::optional<int> ramMb;
    std::optional<int> maxFps;
    std::optional<bool> highFps;
};

// Текущие значения инстанса из bluestacks.conf (только чтение).
EmulatorSettings ReadSettings(const BluestacksConf& conf, const std::string& instance);

struct HostLimits {
    int logicalCpus = 0;         // 0 = неизвестно
    std::uint64_t ramMb = 0;     // 0 = неизвестно
};
HostLimits DetectHostLimits();

struct ValidationIssue {
    std::string field;
    std::string message;
    bool blocking = false;
};

struct SettingsChange {
    std::string key;                          // ключ в bluestacks.conf (без префикса инстанса)
    std::string label;
    std::optional<std::string> currentValue;
    std::string newValue;
    bool requiresRestart = true;              // предполагается: BlueStacks применяет их при запуске
};

struct SettingsPlan {
    std::vector<SettingsChange> changes;
    std::vector<ValidationIssue> issues;

    bool Ok() const;               // нет блокирующих замечаний
    bool RequiresRestart() const;
};

// Проверяет запрошенные значения (заданные поля) и строит список изменений.
// Диапазоны это проверка правдоподобия и лимитов хоста, а не лимиты BlueStacks.
SettingsPlan PlanChanges(const EmulatorSettings& current, const EmulatorSettings& requested,
                         const HostLimits& host);

}  // namespace adl::settings