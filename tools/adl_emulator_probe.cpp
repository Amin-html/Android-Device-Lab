#include <iostream>
#include <optional>
#include <string>

#include "emulator/BluestacksInstall.h"
#include "emulator/EmulatorManager.h"

namespace {
template <typename T>
void Show(const char* label, const std::optional<T>& v, const char* unit = "") {
    std::cout << "    " << label << ": ";
    if (v) {
        std::cout << *v << unit;
    } else {
        std::cout << "(unavailable)";
    }
    std::cout << "\n";
}

void PrintInstance(const adl::emulator::InstanceInfo& i) {
    std::cout << "  - " << i.name << " [" << (i.vmState.empty() ? "unknown" : i.vmState) << "]\n";
    if (!i.error.empty()) {
        std::cout << "    ! " << i.error << "\n";
        return;
    }
    Show("CPUs (VM setting)", i.cpus);
    Show("Memory (VM setting)", i.memoryMb, " (raw value)");
    Show("VRAM (VM setting)", i.vramMb);
    std::cout << "    ADB endpoint: " << (i.adbEndpoint.empty() ? "(unknown)" : i.adbEndpoint) << "\n";
}
}  // namespace

// Использование:
//   adl_emulator_probe                      список инстансов (только чтение)
//   adl_emulator_probe start <имя> --yes    запустить инстанс
//   adl_emulator_probe stop <имя> --yes     мягко остановить (ACPI power button)
//   adl_emulator_probe stop <имя> --yes --force   жёстко остановить (poweroff)
int main(int argc, char** argv) {
    using namespace adl::emulator;

    const auto detected = DetectBluestacks();
    if (!detected.Ok()) {
        std::cout << "BlueStacks not detected:\n";
        for (const auto& p : detected.problems) {
            std::cout << "  ! " << p << "\n";
        }
        return 2;
    }
    const auto& install = *detected.install;
    std::cout << "BlueStacks " << install.version << "\n";
    std::cout << "  install dir: " << install.installDir.string() << "\n";
    std::cout << "  data dir:    " << install.dataDir.string() << "\n";

    EmulatorManager manager(install);
    const std::string command = argc > 1 ? argv[1] : "list";

    if (command == "start" || command == "stop") {
        if (argc < 3) {
            std::cout << "usage: adl_emulator_probe " << command << " <instance> --yes\n";
            return 3;
        }
        const std::string name = argv[2];
        bool yes = false;
        bool force = false;
        for (int i = 3; i < argc; ++i) {
            const std::string flag = argv[i];
            yes = yes || flag == "--yes";
            force = force || flag == "--force";
        }
        if (!yes) {
            std::cout << "This changes the state of the emulator. Re-run with --yes to confirm.\n";
            return 3;
        }
        if (command == "start") {
            const auto r = manager.StartInstance(name);
            if (!r.Ok()) {
                std::cout << "Start: ERROR: " << r.error << "\n";
                return 1;
            }
            std::cout << (r.value->alreadyRunning ? "Already running\n" : "VM is running\n");
            PrintInstance(r.value->instance);
            return 0;
        }
        const auto s = manager.StopInstance(name, force ? StopMode::Force : StopMode::Graceful);
        std::cout << (s.ok ? "Stopped\n" : "Stop: ERROR: " + s.error + "\n");
        return s.ok ? 0 : 1;
    }

    const auto list = manager.ListInstances();
    if (!list.Ok()) {
        std::cout << "Instances: ERROR: " << list.error << "\n";
        return 1;
    }
    std::cout << "Instances: " << list.value->size() << "\n";
    for (const auto& i : *list.value) {
        PrintInstance(i);
    }
    return 0;
}