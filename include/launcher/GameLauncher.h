#pragma once
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "diagnostics/AppCache.h"
#include "emulator/BluestacksInstall.h"
#include "emulator/EmulatorManager.h"

namespace adl::launcher {

// Пакеты Free Fire: обычная версия и MAX.
const std::vector<std::string>& FreeFirePackages();

// Поиск по названию или имени пакета без учёта регистра; пустой запрос возвращает всё.
std::vector<diagnostics::InstalledApp> SearchApps(const std::vector<diagnostics::InstalledApp>& apps,
                                                  std::string_view query);

std::vector<diagnostics::InstalledApp> FindFreeFire(const std::vector<diagnostics::InstalledApp>& apps);

struct LaunchStatus {
    bool ok = false;
    std::uint32_t pid = 0;   // PID запущенного HD-Player.exe (вспомогательный процесс команды)
    std::string message;
};

class GameLauncher {
public:
    explicit GameLauncher(emulator::BluestacksInstall install, emulator::DetachedStarter starter = {});

    // Отправляет BlueStacks команду запуска приложения. Результат внутри Android не проверяется:
    // источника состояния приложения без рабочей оболочки ADB нет.
    LaunchStatus Launch(const emulator::InstanceInfo& instance, const std::string& package,
                        const std::vector<diagnostics::InstalledApp>& catalog) const;

private:
    emulator::BluestacksInstall m_install;
    emulator::DetachedStarter m_starter;
};

}  // namespace adl::launcher