#include <charconv>
#include <filesystem>
#include <iostream>
#include <optional>
#include <string>
#include <system_error>
#include <vector>

#include "emulator/BluestacksInstall.h"
#include "emulator/EmulatorManager.h"
#include "settings/BluestacksConf.h"
#include "settings/ConfigBackup.h"
#include "settings/EmulatorSettings.h"

namespace {

bool ParseInt(const std::string& text, int& out) {
    const auto [ptr, ec] = std::from_chars(text.data(), text.data() + text.size(), out);
    return ec == std::errc() && ptr == text.data() + text.size();
}

template <typename T>
void Print(const char* label, const std::optional<T>& v, const char* unit = "") {
    std::cout << "  " << label << ": ";
    if (v) {
        std::cout << *v << unit;
    } else {
        std::cout << "(unavailable)";
    }
    std::cout << "\n";
}

void Usage() {
    std::cout << "usage:\n"
                 "  adl_settings show [instance]\n"
                 "  adl_settings plan [instance] [--width N --height N] [--dpi N] [--cpus N]\n"
                 "                    [--ram MB] [--fps N] [--high-fps 0|1] [--backup]\n"
                 "This tool never modifies BlueStacks files.\n";
}

}  // namespace

int main(int argc, char** argv) {
    using namespace adl;

    const std::string command = argc > 1 ? argv[1] : "show";
    if (command != "show" && command != "plan") {
        Usage();
        return 3;
    }

    std::string instance;
    settings::EmulatorSettings requested;
    bool backup = false;
    for (int i = 2; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--backup") {
            backup = true;
            continue;
        }
        if (arg.rfind("--", 0) == 0) {
            int value = 0;
            if (i + 1 >= argc || !ParseInt(argv[i + 1], value)) {
                std::cout << "missing or invalid number for " << arg << "\n";
                return 3;
            }
            ++i;
            if (arg == "--width") {
                requested.width = value;
            } else if (arg == "--height") {
                requested.height = value;
            } else if (arg == "--dpi") {
                requested.dpi = value;
            } else if (arg == "--cpus") {
                requested.cpus = value;
            } else if (arg == "--ram") {
                requested.ramMb = value;
            } else if (arg == "--fps") {
                requested.maxFps = value;
            } else if (arg == "--high-fps" && (value == 0 || value == 1)) {
                requested.highFps = (value == 1);
            } else {
                std::cout << "unknown or invalid option: " << arg << "\n";
                return 3;
            }
            continue;
        }
        instance = arg;
    }

    const auto detected = emulator::DetectBluestacks();
    if (!detected.Ok()) {
        std::cout << "BlueStacks not detected\n";
        return 2;
    }
    const auto& install = *detected.install;

    if (instance.empty()) {
        emulator::EmulatorManager manager(install);
        const auto list = manager.ListInstances();
        if (!list.Ok() || list.value->empty()) {
            std::cout << "No BlueStacks instances found\n";
            return 1;
        }
        instance = list.value->front().name;
    }

    const auto confPath = install.userDefinedDir / "bluestacks.conf";
    std::string error;
    const auto conf = settings::BluestacksConf::Load(confPath, &error);
    if (!conf) {
        std::cout << "Cannot read bluestacks.conf: " << error << "\n";
        return 1;
    }
    const auto current = settings::ReadSettings(*conf, instance);

    std::cout << "Instance: " << instance << "\nCurrent settings (bluestacks.conf):\n";
    Print("Width (px)", current.width);
    Print("Height (px)", current.height);
    Print("DPI", current.dpi);
    Print("CPU cores", current.cpus);
    Print("Memory", current.ramMb, " MB");
    Print("Max FPS", current.maxFps);
    Print("High FPS", current.highFps);
    std::cout << "  Performance mode / orientation: no known source in bluestacks.conf\n";

    if (command == "show") {
        return 0;
    }

    const auto host = settings::DetectHostLimits();
    std::cout << "\nHost: " << host.logicalCpus << " logical processors, " << host.ramMb << " MB RAM\n";

    const auto plan = settings::PlanChanges(current, requested, host);
    if (plan.changes.empty() && plan.issues.empty()) {
        std::cout << "\nNothing to change.\n";
        return 0;
    }
    if (!plan.changes.empty()) {
        std::cout << "\nPlanned changes:\n";
        for (const auto& c : plan.changes) {
            std::cout << "  " << c.label << ": " << (c.currentValue ? *c.currentValue : "(unknown)")
                      << " -> " << c.newValue << "\n";
        }
    }
    for (const auto& i : plan.issues) {
        std::cout << (i.blocking ? "  ERROR " : "  warning ") << "[" << i.field << "] " << i.message << "\n";
    }
    if (!plan.Ok()) {
        std::cout << "\nThe plan has errors; nothing was changed or backed up.\n";
        return 1;
    }
    if (plan.RequiresRestart()) {
        std::cout << "\nRestart required: BlueStacks applies these settings when the instance starts (assumed).\n";
    }

    if (backup) {
        std::vector<std::filesystem::path> sources{confPath};
        const auto instanceDir = install.dataDir / instance;
        std::error_code ec;
        for (const auto& extra : {instanceDir / ("oem_" + instance + ".cfg"), instanceDir / (instance + ".bstk")}) {
            if (std::filesystem::is_regular_file(extra, ec)) {
                sources.push_back(extra);
            }
        }
        const auto backupDir = std::filesystem::current_path() / "config" / "backups";
        const auto result = settings::BackupFiles(sources, backupDir, settings::MakeTimestamp());
        if (!result.Ok()) {
            std::cout << "\nBackup failed: " << result.error << "\n";
            return 1;
        }
        std::cout << "\nBackup created (verified):\n";
        for (const auto& f : result.files) {
            std::cout << "  " << f.string() << "\n";
        }
    }

    std::cout << "\nTo apply these values, change them in BlueStacks itself (instance settings or the\n"
                 "Multi-instance Manager) and restart the instance. This tool does not modify BlueStacks files.\n";
    return 0;
}