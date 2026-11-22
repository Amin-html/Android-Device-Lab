#pragma once
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "core/ProcessLauncher.h"
#include "core/ProcessRunner.h"
#include "emulator/BluestacksInstall.h"
#include "emulator/VmInfoParsers.h"

namespace adl::emulator {

using VmCommandRunner = std::function<core::ProcessResult(
    const std::filesystem::path&, const std::vector<std::string>&, const core::ProcessOptions&)>;

using DetachedStarter = std::function<core::LaunchResult(
    const std::filesystem::path&, const std::vector<std::string>&, const std::filesystem::path&)>;

template <typename T>
struct EmulatorResult {
    std::optional<T> value;
    std::string error;
    bool Ok() const { return value.has_value(); }
};

struct EmulatorStatus {
    bool ok = false;
    std::string error;

    static EmulatorStatus Success() { return EmulatorStatus{true, {}}; }
    static EmulatorStatus Failure(std::string message) {
        return EmulatorStatus{false, std::move(message)};
    }
};

struct InstanceInfo {
    std::string name;
    bool running = false;
    std::string vmState;                    // как вернул BstkVMMgr
    std::optional<std::uint32_t> memoryMb;  // настройки VM, а не данные Android
    std::optional<std::uint32_t> cpus;
    std::optional<std::uint32_t> vramMb;
    std::optional<int> adbHostPort;
    std::string adbEndpoint;                // 127.0.0.1:<port>, пусто если порт неизвестен
    std::string error;                      // пусто, если данные получены
};

struct WaitOptions {
    std::chrono::milliseconds timeout{std::chrono::seconds(120)};
    std::chrono::milliseconds pollInterval{std::chrono::seconds(1)};
};

struct StartResult {
    InstanceInfo instance;
    bool alreadyRunning = false;
};

enum class StopMode {
    Graceful,  // controlvm acpipowerbutton: гостю посылается нажатие кнопки питания
    Force      // controlvm poweroff: жёсткая остановка, возможна потеря несохранённых данных
};

// Допустимое имя инстанса: буквы, цифры, '_', '-', '.', не начинается с '-' или '.'.
bool IsValidInstanceName(std::string_view name);

class EmulatorManager {
public:
    explicit EmulatorManager(BluestacksInstall install, VmCommandRunner runner = {},
                             DetachedStarter starter = {},
                             std::chrono::milliseconds timeout = std::chrono::seconds(10));

    EmulatorResult<std::vector<InstanceInfo>> ListInstances() const;
    EmulatorResult<InstanceInfo> GetInstance(const std::string& name) const;

    // Запускает HD-Player.exe --instance <name> и ждёт состояния VM "running".
    // Не означает, что Android уже загрузился: готовность ADB проверяется отдельно.
    EmulatorResult<StartResult> StartInstance(const std::string& name,
                                              const WaitOptions& wait = {}) const;

    // Останавливает инстанс и ждёт, пока VM перестанет быть "running".
    // Если инстанс уже остановлен, возвращает успех без действий.
    EmulatorStatus StopInstance(
        const std::string& name, StopMode mode = StopMode::Graceful,
        const WaitOptions& wait = {std::chrono::seconds(30), std::chrono::seconds(1)}) const;

private:
    core::ProcessResult Run(const std::vector<std::string>& args) const;
    InstanceInfo QueryInstance(const std::string& name) const;

    BluestacksInstall m_install;
    VmCommandRunner m_runner;
    DetachedStarter m_starter;
    std::chrono::milliseconds m_timeout;
};

}  // namespace adl::emulator