#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <iostream>
#include <string>

#include "diagnostics/AppCache.h"
#include "emulator/BluestacksInstall.h"
#include "emulator/EmulatorManager.h"
#include "launcher/GameLauncher.h"

namespace {

void Usage() {
    std::cout << "usage:\n"
                 "  adl_apps list [text]                         list/search apps from the BlueStacks app cache\n"
                 "  adl_apps freefire                            show Free Fire packages found\n"
                 "  adl_apps launch <package> --yes [--instance NAME]\n";
}

void Print(const adl::diagnostics::InstalledApp& app) {
    std::cout << "  " << app.package << "   " << app.label << "   " << app.versionName << "\n";
}

}  // namespace

int main(int argc, char** argv) {
    using namespace adl;
    SetConsoleOutputCP(CP_UTF8);

    const std::string command = argc > 1 ? argv[1] : "list";
    if (command != "list" && command != "freefire" && command != "launch") {
        Usage();
        return 3;
    }

    std::string instanceName;
    std::string text;
    std::string package;
    bool yes = false;
    for (int i = 2; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--yes") {
            yes = true;
        } else if (arg == "--instance" && i + 1 < argc) {
            instanceName = argv[++i];
        } else if (command == "launch" && package.empty()) {
            package = arg;
        } else if (command == "list" && text.empty()) {
            text = arg;
        } else {
            Usage();
            return 3;
        }
    }

    const auto detected = emulator::DetectBluestacks();
    if (!detected.Ok()) {
        std::cout << "BlueStacks not detected\n";
        return 2;
    }
    const auto& install = *detected.install;
    emulator::EmulatorManager manager(install);

    if (instanceName.empty()) {
        const auto list = manager.ListInstances();
        if (!list.Ok() || list.value->empty()) {
            std::cout << "No BlueStacks instances found\n";
            return 1;
        }
        instanceName = list.value->front().name;
        for (const auto& i : *list.value) {
            if (i.running) {
                instanceName = i.name;
                break;
            }
        }
    }

    const auto cache = diagnostics::LoadAppCache(install.dataDir / instanceName / "AppCache" / "AppCache.json");
    if (!cache.Ok()) {
        std::cout << "Cannot read the app list: " << cache.error << "\n";
        return 1;
    }
    const auto& apps = *cache.apps;

    if (command == "list") {
        const auto found = launcher::SearchApps(apps, text);
        std::cout << "Instance " << instanceName << ": " << found.size() << " app(s) (source: BlueStacks app cache)\n";
        for (const auto& app : found) {
            Print(app);
        }
        return 0;
    }

    if (command == "freefire") {
        const auto found = launcher::FindFreeFire(apps);
        if (found.empty()) {
            std::cout << "Free Fire is not in the app list of " << instanceName << "\n";
            return 1;
        }
        for (const auto& app : found) {
            Print(app);
        }
        return 0;
    }

    // launch
    if (package.empty() || !yes) {
        std::cout << "usage: adl_apps launch <package> --yes [--instance NAME]\n";
        return 3;
    }
    const auto instance = manager.GetInstance(instanceName);
    if (!instance.Ok()) {
        std::cout << "Instance error: " << instance.error << "\n";
        return 1;
    }
    launcher::GameLauncher gameLauncher(install);
    const auto status = gameLauncher.Launch(*instance.value, package, apps);
    std::cout << (status.ok ? "OK: " : "ERROR: ") << status.message << "\n";
    std::cout << "Note: the game may behave differently in an emulator; this tool does not modify games "
                 "or bypass any protection.\n";
    return status.ok ? 0 : 1;
}