#include <iostream>
#include <optional>
#include <string>

#include "adb/AdbClient.h"
#include "adb/AdbLocator.h"
#include "diagnostics/AppCache.h"
#include "diagnostics/Diagnostics.h"
#include "emulator/BluestacksInstall.h"
#include "emulator/EmulatorManager.h"
#include "settings/BluestacksConf.h"

// Использование: adl_diag [имя_инстанса]
int main(int argc, char** argv) {
    using namespace adl;

    const auto detected = emulator::DetectBluestacks();
    if (!detected.Ok()) {
        std::cout << "BlueStacks not detected:\n";
        for (const auto& p : detected.problems) {
            std::cout << "  ! " << p << "\n";
        }
        return 2;
    }
    const auto& install = *detected.install;
    emulator::EmulatorManager manager(install);

    std::string name = argc > 1 ? argv[1] : "";
    if (name.empty()) {
        const auto list = manager.ListInstances();
        if (!list.Ok() || list.value->empty()) {
            std::cout << "No BlueStacks instances found\n";
            return 1;
        }
        name = list.value->front().name;
        for (const auto& i : *list.value) {
            if (i.running) {
                name = i.name;
                break;
            }
        }
    }

    diagnostics::DiagnosticsInputs in;
    in.instanceName = name;

    const auto instance = manager.GetInstance(name);
    if (instance.Ok()) {
        in.instance = *instance.value;
    } else {
        in.instanceError = instance.error;
    }

    std::string error;
    in.conf = settings::BluestacksConf::Load(install.userDefinedDir / "bluestacks.conf", &error);
    if (!in.conf) {
        in.confError = error;
    }

    const auto cache = diagnostics::LoadAppCache(install.dataDir / name / "AppCache" / "AppCache.json");
    if (cache.Ok()) {
        in.apps = cache.apps;
    } else {
        in.appsError = cache.error;
    }

    const auto located = adb::LocateAdb();
    if (!located.Ok()) {
        in.adbError = "ADB not found";
    } else {
        const adb::AdbClient client(located.found->path);
        const auto devices = client.Devices();
        if (!devices.Ok()) {
            in.adbError = devices.error;
        } else {
            const std::optional<int> port = in.instance ? in.instance->adbHostPort : std::nullopt;
            const std::string serial = diagnostics::PickDeviceSerial(*devices.value, port);
            if (serial.empty()) {
                in.adbError = "no online ADB device matches this instance";
            } else {
                diagnostics::CollectDeviceProps(client, serial, in);
            }
        }
    }

    const auto report = diagnostics::BuildDiagnostics(in);
    std::cout << "Instance: " << name << "\n";
    std::string category;
    for (const auto& item : report.items) {
        if (item.category != category) {
            category = item.category;
            std::cout << "\n[" << category << "]\n";
        }
        std::cout << "  " << item.name << ": " << (item.value ? *item.value : "(unavailable)")
                  << "   <" << item.source << ">\n";
        if (!item.note.empty()) {
            std::cout << "      note: " << item.note << "\n";
        }
    }
    if (!report.warnings.empty()) {
        std::cout << "\nWarnings:\n";
        for (const auto& w : report.warnings) {
            std::cout << "  ! " << w << "\n";
        }
    }
    return 0;
}