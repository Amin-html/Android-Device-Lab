#pragma once
// Связка GUI с ядром: без виджетов. Все функции блокирующие и вызываются из рабочих потоков.
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "diagnostics/AppCache.h"
#include "diagnostics/Diagnostics.h"
#include "emulator/EmulatorManager.h"
#include "settings/AndroidDisplay.h"
#include "settings/EmulatorSettings.h"

namespace adl::gui {

struct Context {
    std::filesystem::path appDir;
    std::string adbPath;   // из настроек приложения
    std::string instance;  // выбранный инстанс, пусто = выбрать автоматически
};

struct Snapshot {
    bool bluestacksFound = false;
    std::string bluestacksVersion;
    std::vector<std::string> problems;
    std::vector<emulator::InstanceInfo> instances;
    std::string instance;
    bool running = false;
    std::string adbPath;
    std::string adbSource;
    std::string serial;  // пусто = устройство не подключено
    std::string adbError;
    diagnostics::DiagnosticsReport report;
    std::optional<std::vector<diagnostics::InstalledApp>> apps;
    std::string appsError;
    settings::EmulatorSettings current;
    bool settingsAvailable = false;
};

struct ActionResult {
    bool ok = false;
    std::string message;
};

Snapshot Collect(const Context& context);
ActionResult StartInstance(const Context& context);
ActionResult StopInstance(const Context& context, bool force);
ActionResult LaunchApp(const Context& context, const std::string& package);
ActionResult StopApp(const Context& context, const std::string& package);
ActionResult AppState(const Context& context, const std::string& package);
ActionResult ApplyDisplay(const Context& context, const settings::DisplayRequest& request);
ActionResult RestoreDisplay(const Context& context, const std::filesystem::path& backup);
ActionResult ResetDisplay(const Context& context);
ActionResult BackupConfigs(const Context& context);

}  // namespace adl::gui
