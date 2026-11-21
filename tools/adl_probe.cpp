#include <iostream>
#include <optional>

#include "adb/AdbClient.h"
#include "adb/AdbLocator.h"

namespace {
template <typename T>
void Show(const char* label, const std::optional<T>& v) {
    std::cout << "  " << label << ": ";
    if (v) {
        std::cout << *v;
    } else {
        std::cout << "(unavailable)";
    }
    std::cout << "\n";
}
}  // namespace

int main(int argc, char** argv) {
    using namespace adl::adb;

    const auto located = LocateAdb();
    std::cout << "ADB search:\n";
    for (const auto& a : located.attempts) {
        std::cout << "  " << a << "\n";
    }
    if (!located.Ok()) {
        std::cout << "ADB not found\n";
        return 2;
    }
    std::cout << "Using: " << located.found->path.string() << " [" << located.found->source << "]\n";

    AdbClient client(located.found->path);

    const auto version = client.Version();
    std::cout << "Version: " << (version.Ok() ? *version.value : "ERROR: " + version.error) << "\n";

    const auto server = client.StartServer();
    std::cout << "Server: " << (server.ok ? "running" : "ERROR: " + server.error) << "\n";

    if (argc > 1) {
        const auto c = client.Connect(argv[1]);
        std::cout << "Connect " << argv[1] << ": " << (c.ok ? "ok" : "ERROR: " + c.error) << "\n";
    }

    const auto devices = client.Devices();
    if (!devices.Ok()) {
        std::cout << "Devices: ERROR: " << devices.error << "\n";
        return 1;
    }
    std::cout << "Devices: " << devices.value->size() << "\n";
    for (const auto& d : *devices.value) {
        std::cout << " - " << d.serial << " [" << d.state << "]\n";
        if (!d.IsOnline()) {
            continue;
        }
        const auto info = client.GetDeviceInfo(d.serial);
        Show("Android", info.androidVersion);
        Show("API level", info.apiLevel);
        Show("Manufacturer", info.manufacturer);
        Show("Model", info.model);
        Show("CPU ABI", info.cpuAbi);
        Show("CPU model", info.cpuModel);
        Show("CPU cores", info.cpuCores);
        Show("DPI", info.densityDpi);
        Show("RAM (kB)", info.memTotalKb);
        if (info.screen) {
            std::cout << "  Screen: " << info.screen->width << "x" << info.screen->height << "\n";
        } else {
            std::cout << "  Screen: (unavailable)\n";
        }
        for (const auto& e : info.errors) {
            std::cout << "  ! " << e << "\n";
        }
        const auto packages = client.ListPackages(d.serial, true);
        if (packages.Ok()) {
            std::cout << "  Third-party packages: " << packages.value->size() << "\n";
            for (const auto& p : *packages.value) {
                std::cout << "    " << p << "\n";
            }
        } else {
            std::cout << "  Packages: ERROR: " << packages.error << "\n";
        }
    }
    return 0;
}