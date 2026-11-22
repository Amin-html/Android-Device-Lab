#include <iostream>
#include <optional>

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
}  // namespace

int main() {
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
    const auto list = manager.ListInstances();
    if (!list.Ok()) {
        std::cout << "Instances: ERROR: " << list.error << "\n";
        return 1;
    }
    std::cout << "Instances: " << list.value->size() << "\n";
    for (const auto& i : *list.value) {
        std::cout << "  - " << i.name << " [" << (i.vmState.empty() ? "unknown" : i.vmState) << "]\n";
        if (!i.error.empty()) {
            std::cout << "    ! " << i.error << "\n";
            continue;
        }
        Show("CPUs (VM setting)", i.cpus);
        Show("Memory (VM setting)", i.memoryMb, " (raw value)");
        Show("VRAM (VM setting)", i.vramMb);
        std::cout << "    ADB endpoint: " << (i.adbEndpoint.empty() ? "(unknown)" : i.adbEndpoint) << "\n";
    }
    return 0;
}