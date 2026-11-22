#pragma once
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "core/ProcessRunner.h"
#include "emulator/BluestacksInstall.h"
#include "emulator/VmInfoParsers.h"

namespace adl::emulator {

using VmCommandRunner = std::function<core::ProcessResult(
    const std::filesystem::path&, const std::vector<std::string>&, const core::ProcessOptions&)>;

template <typename T>
struct EmulatorResult {
    std::optional<T> value;
    std::string error;
    bool Ok() const { return value.has_value(); }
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

// Допустимое имя инстанса: буквы, цифры, '_', '-', '.', не начинается с '-' или '.'.
bool IsValidInstanceName(std::string_view name);

class EmulatorManager {
public:
    explicit EmulatorManager(BluestacksInstall install, VmCommandRunner runner = {},
                             std::chrono::milliseconds timeout = std::chrono::seconds(10));

    EmulatorResult<std::vector<InstanceInfo>> ListInstances() const;
    EmulatorResult<InstanceInfo> GetInstance(const std::string& name) const;

private:
    core::ProcessResult Run(const std::vector<std::string>& args) const;
    InstanceInfo QueryInstance(const std::string& name) const;

    BluestacksInstall m_install;
    VmCommandRunner m_runner;
    std::chrono::milliseconds m_timeout;
};

}  // namespace adl::emulator