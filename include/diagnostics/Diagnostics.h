#pragma once
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "adb/AdbClient.h"
#include "diagnostics/AppCache.h"
#include "emulator/EmulatorManager.h"
#include "settings/BluestacksConf.h"

namespace adl::diagnostics {

struct DiagnosticItem {
    std::string category;
    std::string name;
    std::optional<std::string> value;  // пусто = недоступно
    std::string source;                // откуда получено значение
    std::string note;
};

struct DiagnosticsInputs {
    std::string instanceName;
    std::optional<emulator::InstanceInfo> instance;
    std::string instanceError;
    std::string adbSerial;
    std::map<std::string, std::string> deviceProps;
    std::vector<std::string> deviceErrors;
    std::string adbError;
    std::optional<settings::BluestacksConf> conf;
    std::string confError;
    std::optional<std::vector<InstalledApp>> apps;
    std::string appsError;
};

struct DiagnosticsReport {
    std::vector<DiagnosticItem> items;
    std::vector<std::string> warnings;

    const DiagnosticItem* Find(const std::string& name) const;
};

// Свойства Android, которые читает диагностика (только getprop).
const std::vector<std::string>& DeviceDiagnosticProps();

// Читает свойства устройства. Если первый же запрос не удался, остальные не выполняются.
void CollectDeviceProps(const adb::AdbClient& client, const std::string& serial,
                        DiagnosticsInputs& inputs);

// Выбирает ADB-устройство инстанса. Если порт известен, а подходящего устройства нет,
// возвращает пустую строку (никакого угадывания).
std::string PickDeviceSerial(const std::vector<adb::AdbDevice>& devices,
                             std::optional<int> adbPort);

// "196608" -> "3.0" (старшие 16 бит: major, младшие: minor); нечисловое значение возвращается как есть.
std::string FormatGlesVersion(const std::string& raw);

DiagnosticsReport BuildDiagnostics(const DiagnosticsInputs& inputs);

}  // namespace adl::diagnostics