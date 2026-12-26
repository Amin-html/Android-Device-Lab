#include "gui/Backend.h"

#include <system_error>

#include "adb/AdbClient.h"
#include "adb/AdbLocator.h"
#include "emulator/BluestacksInstall.h"
#include "launcher/GameLauncher.h"
#include "logging/Logger.h"
#include "settings/BluestacksConf.h"
#include "settings/ConfigBackup.h"

namespace adl::gui {
namespace {

std::filesystem::path FromUtf8(const std::string& s) {
    return std::filesystem::path(std::u8string(s.begin(), s.end()));
}

std::string ToUtf8(const std::filesystem::path& p) {
    const auto u = p.u8string();
    return std::string(u.begin(), u.end());
}

ActionResult Done(std::string message) { return {true, std::move(message)}; }
ActionResult Error(std::string message) {
    logging::GetLogger()->error("{}", message);
    return {false, std::move(message)};
}

std::string PickInstance(const std::string& wanted, const std::vector<emulator::InstanceInfo>& list) {
    for (const auto& i : list) {
        if (i.name == wanted) {
            return wanted;
        }
    }
    for (const auto& i : list) {
        if (i.running) {
            return i.name;
        }
    }
    return list.empty() ? std::string() : list.front().name;
}

adb::AdbLocateResult FindAdb(const Context& context) {
    adb::AdbLocatorOptions options;
    options.configuredPath = FromUtf8(context.adbPath);
    return adb::LocateAdb(options);
}

// Подключает ADB к инстансу и возвращает serial именно этого инстанса.
std::string ConnectSerial(const adb::AdbClient& client, const emulator::InstanceInfo& instance,
                          std::string& error) {
    if (!instance.running) {
        error = "instance is not running";
        return {};
    }
    std::string connectError;
    if (!instance.adbEndpoint.empty()) {
        const auto status = client.Connect(instance.adbEndpoint);
        if (!status.ok) {
            connectError = status.error;
        }
    }
    const auto devices = client.Devices();
    if (!devices.Ok()) {
        error = devices.error;
        return {};
    }
    const auto serial = diagnostics::PickDeviceSerial(*devices.value, instance.adbHostPort);
    if (serial.empty()) {
        error = connectError.empty() ? "no online ADB device matches this instance" : connectError;
    }
    return serial;
}

struct Device {
    std::optional<adb::AdbClient> client;
    std::string serial;
    std::string error;
    bool Ok() const { return client && !serial.empty(); }
};

Device OpenDevice(const Context& context) {
    Device device;
    const auto detected = emulator::DetectBluestacks();
    if (!detected.Ok()) {
        device.error = "BlueStacks not detected";
        return device;
    }
    const auto instance = emulator::EmulatorManager(*detected.install).GetInstance(context.instance);
    if (!instance.Ok()) {
        device.error = instance.error;
        return device;
    }
    const auto located = FindAdb(context);
    if (!located.Ok()) {
        device.error = "ADB not found";
        return device;
    }
    device.client.emplace(located.found->path);
    device.serial = ConnectSerial(*device.client, *instance.value, device.error);
    return device;
}

}  // namespace

Snapshot Collect(const Context& context) {
    Snapshot snapshot;
    const auto detected = emulator::DetectBluestacks();
    const auto located = FindAdb(context);
    if (located.Ok()) {
        snapshot.adbPath = ToUtf8(located.found->path);
        snapshot.adbSource = located.found->source;
    }
    if (!detected.Ok()) {
        snapshot.problems = detected.problems;
        snapshot.adbError = located.Ok() ? "BlueStacks not detected" : "ADB not found";
        return snapshot;
    }
    const auto& install = *detected.install;
    snapshot.bluestacksFound = true;
    snapshot.bluestacksVersion = install.version;

    emulator::EmulatorManager manager(install);
    const auto list = manager.ListInstances();
    if (!list.Ok()) {
        snapshot.problems.push_back(list.error);
        return snapshot;
    }
    snapshot.instances = *list.value;
    snapshot.instance = PickInstance(context.instance, snapshot.instances);

    diagnostics::DiagnosticsInputs in;
    in.instanceName = snapshot.instance;
    for (const auto& i : snapshot.instances) {
        if (i.name == snapshot.instance) {
            snapshot.running = i.running;
            if (i.error.empty()) {
                in.instance = i;
            } else {
                in.instanceError = i.error;
            }
        }
    }

    std::string error;
    in.conf = settings::BluestacksConf::Load(install.userDefinedDir / "bluestacks.conf", &error);
    if (in.conf) {
        snapshot.current = settings::ReadSettings(*in.conf, snapshot.instance);
        snapshot.settingsAvailable = true;
    } else {
        in.confError = error;
    }

    if (!snapshot.instance.empty()) {
        const auto cache = diagnostics::LoadAppCache(install.dataDir / snapshot.instance /
                                                     "AppCache" / "AppCache.json");
        if (cache.Ok()) {
            in.apps = cache.apps;
        } else {
            in.appsError = cache.error;
        }
    }
    snapshot.apps = in.apps;
    snapshot.appsError = in.appsError;

    if (!located.Ok()) {
        in.adbError = "ADB not found";
    } else if (!in.instance) {
        in.adbError = "no instance";
    } else {
        const adb::AdbClient client(located.found->path);
        snapshot.serial = ConnectSerial(client, *in.instance, in.adbError);
        if (!snapshot.serial.empty()) {
            diagnostics::CollectDeviceProps(client, snapshot.serial, in);
        }
    }
    snapshot.adbError = in.adbError;
    snapshot.report = diagnostics::BuildDiagnostics(in);
    return snapshot;
}

ActionResult StartInstance(const Context& context) {
    const auto detected = emulator::DetectBluestacks();
    if (!detected.Ok()) {
        return Error("BlueStacks not detected");
    }
    const auto result = emulator::EmulatorManager(*detected.install).StartInstance(context.instance);
    if (!result.Ok()) {
        return Error(result.error);
    }
    return Done(result.value->alreadyRunning
                    ? "Инстанс уже запущен"
                    : "Инстанс запущен. Android ещё может загружаться: обновите статус позже");
}

ActionResult StopInstance(const Context& context, bool force) {
    const auto detected = emulator::DetectBluestacks();
    if (!detected.Ok()) {
        return Error("BlueStacks not detected");
    }
    const auto status = emulator::EmulatorManager(*detected.install)
                            .StopInstance(context.instance, force ? emulator::StopMode::Force
                                                                  : emulator::StopMode::Graceful);
    return status.ok ? Done("Инстанс остановлен") : Error(status.error);
}

ActionResult LaunchApp(const Context& context, const std::string& package) {
    const auto detected = emulator::DetectBluestacks();
    if (!detected.Ok()) {
        return Error("BlueStacks not detected");
    }
    const auto& install = *detected.install;
    const auto instance = emulator::EmulatorManager(install).GetInstance(context.instance);
    if (!instance.Ok()) {
        return Error(instance.error);
    }
    const auto cache = diagnostics::LoadAppCache(install.dataDir / context.instance / "AppCache" /
                                                 "AppCache.json");
    if (!cache.Ok()) {
        return Error(cache.error);
    }
    const auto status =
        launcher::GameLauncher(install).Launch(*instance.value, package, *cache.apps);
    logging::GetLogger()->info("Launch {}: {}", package, status.message);
    return status.ok ? Done("Команда запуска отправлена в BlueStacks") : Error(status.message);
}

ActionResult StopApp(const Context& context, const std::string& package) {
    const auto device = OpenDevice(context);
    if (!device.Ok()) {
        return Error(device.error);
    }
    const auto status = device.client->ForceStopApp(device.serial, package);
    logging::GetLogger()->info("Force-stop {}: {}", package, status.ok ? "ok" : status.error);
    return status.ok ? Done("Приложение остановлено: " + package) : Error(status.error);
}

ActionResult AppState(const Context& context, const std::string& package) {
    const auto device = OpenDevice(context);
    if (!device.Ok()) {
        return Error("Состояние недоступно: " + device.error);
    }
    const auto running = device.client->IsAppRunning(device.serial, package);
    if (!running.Ok()) {
        return Error("Состояние недоступно: " + running.error);
    }
    return Done(package + (*running.value ? ": процесс запущен" : ": процесс не запущен"));
}

ActionResult ApplyDisplay(const Context& context, const settings::DisplayRequest& request) {
    const auto device = OpenDevice(context);
    if (!device.Ok()) {
        return Error(device.error);
    }
    const auto result =
        settings::ApplyDisplay(*device.client, device.serial, request,
                               context.appDir / "config" / "backups", settings::MakeTimestamp());
    return result.ok ? Done("Применено. Резервная копия: " + ToUtf8(result.backupFile))
                     : Error(result.error);
}

ActionResult RestoreDisplay(const Context& context, const std::filesystem::path& backup) {
    const auto device = OpenDevice(context);
    if (!device.Ok()) {
        return Error(device.error);
    }
    const auto result = settings::RestoreDisplay(*device.client, device.serial, backup);
    return result.ok ? Done("Настройки экрана восстановлены") : Error(result.error);
}

ActionResult ResetDisplay(const Context& context) {
    const auto device = OpenDevice(context);
    if (!device.Ok()) {
        return Error(device.error);
    }
    auto status = device.client->SetDisplaySize(device.serial, std::nullopt);
    if (status.ok) {
        status = device.client->SetDensity(device.serial, std::nullopt);
    }
    return status.ok ? Done("Разрешение и DPI сброшены к значениям инстанса") : Error(status.error);
}

ActionResult BackupConfigs(const Context& context) {
    const auto detected = emulator::DetectBluestacks();
    if (!detected.Ok()) {
        return Error("BlueStacks not detected");
    }
    const auto& install = *detected.install;
    std::vector<std::filesystem::path> sources{install.userDefinedDir / "bluestacks.conf"};
    std::error_code ec;
    const auto dir = install.dataDir / context.instance;
    for (const auto& extra :
         {dir / ("oem_" + context.instance + ".cfg"), dir / (context.instance + ".bstk")}) {
        if (std::filesystem::is_regular_file(extra, ec)) {
            sources.push_back(extra);
        }
    }
    const auto result = settings::BackupFiles(sources, context.appDir / "config" / "backups",
                                              settings::MakeTimestamp());
    return result.Ok() ? Done("Создано копий: " + std::to_string(result.files.size()))
                       : Error(result.error);
}

}  // namespace adl::gui
