#pragma once
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "adb/AdbParsers.h"
#include "core/ProcessRunner.h"

namespace adl::adb {

struct AdbStatus {
    bool ok = false;
    std::string error;

    static AdbStatus Success() { return AdbStatus{true, {}}; }
    static AdbStatus Failure(std::string message) { return AdbStatus{false, std::move(message)}; }
};

template <typename T>
struct AdbResult {
    std::optional<T> value;
    std::string error;

    bool Ok() const { return value.has_value(); }
};

// Все поля, которые не удалось получить, остаются пустыми; причины перечислены в errors.
struct DeviceInfo {
    std::string serial;
    std::optional<std::string> androidVersion;
    std::optional<int> apiLevel;
    std::optional<std::string> manufacturer;
    std::optional<std::string> model;
    std::optional<std::string> fingerprint;
    std::optional<std::string> cpuAbi;
    std::optional<std::string> cpuModel;
    std::optional<int> cpuCores;
    std::optional<ScreenSize> screen;
    std::optional<int> densityDpi;
    std::optional<std::uint64_t> memTotalKb;
    std::vector<std::string> errors;
};

// Исполнитель команд; по умолчанию core::RunProcess. Подменяется в тестах.
using CommandRunner = std::function<core::ProcessResult(
    const std::filesystem::path&, const std::vector<std::string>&, const core::ProcessOptions&)>;

class AdbClient {
public:
    explicit AdbClient(std::filesystem::path adbPath, CommandRunner runner = {},
                       std::chrono::milliseconds timeout = std::chrono::seconds(10));

    AdbResult<std::string> Version() const;
    AdbStatus StartServer() const;
    AdbResult<std::vector<AdbDevice>> Devices() const;
    AdbStatus Connect(const std::string& endpoint) const;  // host:port
    AdbResult<bool> IsDeviceOnline(const std::string& serial) const;
    AdbResult<std::string> GetProp(const std::string& serial, const std::string& name) const;
    DeviceInfo GetDeviceInfo(const std::string& serial) const;
    AdbResult<std::vector<std::string>> ListPackages(const std::string& serial,
                                                     bool thirdPartyOnly = false) const;
    AdbStatus LaunchApp(const std::string& serial, const std::string& packageName) const;

    // Состояние и остановка приложения (pidof / am force-stop).
    AdbResult<bool> IsAppRunning(const std::string& serial, const std::string& packageName) const;
    AdbStatus ForceStopApp(const std::string& serial, const std::string& packageName) const;

    // Экран Android: штатные команды wm и settings. Сырой вывод нужен для резервной копии.
    AdbResult<std::string> WmSizeRaw(const std::string& serial) const;
    AdbResult<std::string> WmDensityRaw(const std::string& serial) const;
    AdbResult<std::string> GetSystemSetting(const std::string& serial, const std::string& key) const;
    AdbStatus PutSystemSetting(const std::string& serial, const std::string& key, int value) const;
    AdbStatus SetDisplaySize(const std::string& serial, std::optional<ScreenSize> size) const;  // пусто = reset
    AdbStatus SetDensity(const std::string& serial, std::optional<int> dpi) const;             // пусто = reset

private:
    AdbStatus RunQuiet(const std::string& serial, const std::vector<std::string>& command) const;
    core::ProcessResult Run(const std::vector<std::string>& args,
                            std::chrono::milliseconds timeout) const;
    AdbResult<std::string> RunText(const std::vector<std::string>& args,
                                   std::chrono::milliseconds timeout) const;
    AdbResult<std::string> Shell(const std::string& serial,
                                 const std::vector<std::string>& command) const;

    std::filesystem::path m_adbPath;
    CommandRunner m_runner;
    std::chrono::milliseconds m_timeout;
};

}  // namespace adl::adb