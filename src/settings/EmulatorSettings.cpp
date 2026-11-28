#include "settings/EmulatorSettings.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <utility>

namespace adl::settings {

EmulatorSettings ReadSettings(const BluestacksConf& conf, const std::string& instance) {
    EmulatorSettings s;
    s.width = conf.GetInstanceInt(instance, "fb_width");
    s.height = conf.GetInstanceInt(instance, "fb_height");
    s.dpi = conf.GetInstanceInt(instance, "dpi");
    s.cpus = conf.GetInstanceInt(instance, "cpus");
    s.ramMb = conf.GetInstanceInt(instance, "ram");
    s.maxFps = conf.GetInstanceInt(instance, "max_fps");
    if (const auto v = conf.GetInstance(instance, "enable_high_fps")) {
        if (*v == "1") {
            s.highFps = true;
        } else if (*v == "0") {
            s.highFps = false;
        }
    }
    return s;
}

HostLimits DetectHostLimits() {
    HostLimits limits;
    limits.logicalCpus = static_cast<int>(GetActiveProcessorCount(ALL_PROCESSOR_GROUPS));
    MEMORYSTATUSEX mem{};
    mem.dwLength = sizeof(mem);
    if (GlobalMemoryStatusEx(&mem)) {
        limits.ramMb = mem.ullTotalPhys / (1024ull * 1024ull);
    }
    return limits;
}

bool SettingsPlan::Ok() const {
    for (const auto& issue : issues) {
        if (issue.blocking) {
            return false;
        }
    }
    return true;
}

bool SettingsPlan::RequiresRestart() const {
    for (const auto& change : changes) {
        if (change.requiresRestart) {
            return true;
        }
    }
    return false;
}

SettingsPlan PlanChanges(const EmulatorSettings& current, const EmulatorSettings& requested,
                         const HostLimits& host) {
    SettingsPlan plan;

    auto issue = [&](const char* field, std::string message, bool blocking) {
        ValidationIssue item;
        item.field = field;
        item.message = std::move(message);
        item.blocking = blocking;
        plan.issues.push_back(std::move(item));
    };

    // Возвращает true, если значение задано и допустимо (даже если оно не меняется).
    auto planInt = [&](const char* key, const char* field, const char* label,
                       std::optional<int> cur, std::optional<int> req, long long minValue,
                       long long maxValue, const char* hint) -> bool {
        if (!req) {
            return false;
        }
        if (*req < minValue || *req > maxValue) {
            issue(field,
                  std::string(label) + " must be between " + std::to_string(minValue) + " and " +
                      std::to_string(maxValue) + hint,
                  true);
            return false;
        }
        if (cur && *cur == *req) {
            return true;
        }
        SettingsChange change;
        change.key = key;
        change.label = label;
        if (cur) {
            change.currentValue = std::to_string(*cur);
        }
        change.newValue = std::to_string(*req);
        plan.changes.push_back(std::move(change));
        return true;
    };

    constexpr const char* kPlausible = " (plausibility range)";

    if (requested.width.has_value() != requested.height.has_value()) {
        issue("resolution", "width and height must be set together", true);
    } else {
        planInt("fb_width", "resolution", "Screen width (px)", current.width, requested.width, 320,
                7680, kPlausible);
        planInt("fb_height", "resolution", "Screen height (px)", current.height, requested.height,
                240, 4320, kPlausible);
    }

    planInt("dpi", "dpi", "Density (DPI)", current.dpi, requested.dpi, 72, 640, kPlausible);

    const long long maxCpus = host.logicalCpus > 0 ? host.logicalCpus : 64;
    if (planInt("cpus", "cpus", "CPU cores", current.cpus, requested.cpus, 1, maxCpus,
                host.logicalCpus > 0 ? " (host logical processors)" : kPlausible) &&
        host.logicalCpus > 0 && *requested.cpus == host.logicalCpus) {
        issue("cpus", "using every logical processor leaves nothing for Windows", false);
    }

    const long long maxRam = host.ramMb > 0 ? static_cast<long long>(host.ramMb) : 262144;
    if (planInt("ram", "ram", "Memory (MB)", current.ramMb, requested.ramMb, 1024, maxRam,
                host.ramMb > 0 ? " (host physical memory)" : kPlausible) &&
        host.ramMb > 0 && static_cast<std::uint64_t>(*requested.ramMb) * 100 > host.ramMb * 75) {
        issue("ram", "more than 75% of host memory leaves little for Windows", false);
    }

    planInt("max_fps", "fps", "Max FPS", current.maxFps, requested.maxFps, 1, 240, kPlausible);

    if (requested.highFps && (!current.highFps || *current.highFps != *requested.highFps)) {
        SettingsChange change;
        change.key = "enable_high_fps";
        change.label = "High FPS";
        if (current.highFps) {
            change.currentValue = *current.highFps ? "1" : "0";
        }
        change.newValue = *requested.highFps ? "1" : "0";
        plan.changes.push_back(std::move(change));
    }
    return plan;
}

}  // namespace adl::settings