#include "diagnostics/Diagnostics.h"

#include <charconv>
#include <system_error>
#include <utility>

namespace adl::diagnostics {
namespace {

const char* const kProfileNote = "Emulated device profile defined by BlueStacks, not real hardware";

std::optional<std::string> Prop(const DiagnosticsInputs& in, const std::string& name) {
    const auto it = in.deviceProps.find(name);
    if (it == in.deviceProps.end() || it->second.empty()) {
        return std::nullopt;
    }
    return it->second;
}

std::optional<std::string> Conf(const DiagnosticsInputs& in, const std::string& key) {
    if (!in.conf) {
        return std::nullopt;
    }
    auto value = in.conf->GetInstance(in.instanceName, key);
    if (!value || value->empty()) {
        return std::nullopt;
    }
    return value;
}

void Add(DiagnosticsReport& report, std::string category, std::string name,
         std::optional<std::string> value, std::string source, std::string note = {}) {
    DiagnosticItem item;
    item.category = std::move(category);
    item.name = std::move(name);
    item.value = std::move(value);
    item.source = std::move(source);
    item.note = std::move(note);
    report.items.push_back(std::move(item));
}

}  // namespace

const DiagnosticItem* DiagnosticsReport::Find(const std::string& name) const {
    for (const auto& item : items) {
        if (item.name == name) {
            return &item;
        }
    }
    return nullptr;
}

const std::vector<std::string>& DeviceDiagnosticProps() {
    static const std::vector<std::string> props = {
        "ro.build.version.release", "ro.build.version.sdk", "ro.product.manufacturer",
        "ro.product.model",         "ro.build.fingerprint", "ro.product.cpu.abi",
        "ro.product.cpu.abilist",   "ro.sf.lcd_density",    "ro.opengles.version",
        "ro.hardware.egl"};
    return props;
}

void CollectDeviceProps(const adb::AdbClient& client, const std::string& serial,
                        DiagnosticsInputs& inputs) {
    inputs.adbSerial = serial;
    bool first = true;
    for (const auto& name : DeviceDiagnosticProps()) {
        const auto result = client.GetProp(serial, name);
        if (!result.Ok()) {
            if (first) {
                inputs.adbError = result.error;
                return;
            }
            inputs.deviceErrors.push_back(name + ": " + result.error);
            continue;
        }
        first = false;
        if (!result.value->empty()) {
            inputs.deviceProps[name] = *result.value;
        }
    }
}

std::string PickDeviceSerial(const std::vector<adb::AdbDevice>& devices,
                             std::optional<int> adbPort) {
    if (adbPort) {
        const std::string emulatorSerial = "emulator-" + std::to_string(*adbPort - 1);
        const std::string tcpSerial = "127.0.0.1:" + std::to_string(*adbPort);
        for (const auto& d : devices) {
            if (d.IsOnline() && (d.serial == emulatorSerial || d.serial == tcpSerial)) {
                return d.serial;
            }
        }
        return {};
    }
    std::string only;
    int count = 0;
    for (const auto& d : devices) {
        if (d.IsOnline()) {
            ++count;
            only = d.serial;
        }
    }
    return count == 1 ? only : std::string();
}

std::string FormatGlesVersion(const std::string& raw) {
    unsigned long value = 0;
    const auto [ptr, ec] = std::from_chars(raw.data(), raw.data() + raw.size(), value);
    if (raw.empty() || ec != std::errc() || ptr != raw.data() + raw.size() || value == 0) {
        return raw;
    }
    return std::to_string(value >> 16) + "." + std::to_string(value & 0xFFFFu);
}

DiagnosticsReport BuildDiagnostics(const DiagnosticsInputs& in) {
    DiagnosticsReport r;

    // ---- Подключение ----
    std::optional<std::string> connection;
    std::string connectionNote;
    if (!in.instance) {
        connectionNote = in.instanceError.empty() ? std::string("instance information was not collected")
                                                  : in.instanceError;
    } else if (!in.instance->running) {
        connection = "VM " + (in.instance->vmState.empty() ? std::string("is not running")
                                                           : in.instance->vmState);
    } else if (in.adbSerial.empty()) {
        connection = "VM running; ADB device not found";
        connectionNote = in.adbError;
    } else if (in.deviceProps.empty()) {
        connection = "VM running; ADB device " + in.adbSerial + " is not responding";
        connectionNote = in.adbError;
    } else {
        connection = "VM running; ADB online (" + in.adbSerial + ")";
    }
    Add(r, "Connection", "Emulator Connection Status", connection, "BstkVMMgr + adb", connectionNote);

    std::optional<std::string> vmState;
    if (in.instance && !in.instance->vmState.empty()) {
        vmState = in.instance->vmState;
    }
    Add(r, "Connection", "Instance State", vmState, vmState ? "BstkVMMgr" : "n/a");

    std::optional<std::string> endpoint;
    if (in.instance && !in.instance->adbEndpoint.empty()) {
        endpoint = in.instance->adbEndpoint;
    }
    Add(r, "Connection", "ADB Endpoint", endpoint,
        endpoint ? "BstkVMMgr (VM port forwarding)" : "n/a");

    // ---- Android (getprop) ----
    auto propItem = [&](const char* category, const char* name, const char* prop,
                        std::string note = {}) {
        const auto value = Prop(in, prop);
        if (value) {
            Add(r, category, name, value, std::string("Android getprop (") + prop + ")", note);
        } else {
            Add(r, category, name, std::nullopt, "n/a", "not reported by the device");
        }
    };
    propItem("Android", "Android Version", "ro.build.version.release");
    propItem("Android", "API Level", "ro.build.version.sdk");
    propItem("Android", "Device Manufacturer", "ro.product.manufacturer", kProfileNote);
    propItem("Android", "Device Model", "ro.product.model", kProfileNote);
    propItem("Android", "Build Fingerprint", "ro.build.fingerprint", kProfileNote);
    propItem("Android", "CPU Architecture", "ro.product.cpu.abi");
    propItem("Android", "Supported ABIs", "ro.product.cpu.abilist");

    // ---- Экран ----
    const auto width = Conf(in, "fb_width");
    const auto height = Conf(in, "fb_height");
    if (width && height) {
        Add(r, "Display", "Screen Resolution", *width + "x" + *height,
            "bluestacks.conf (fb_width x fb_height)",
            "Configured display size, not read from the running Android");
    } else {
        Add(r, "Display", "Screen Resolution", std::nullopt, "n/a",
            in.conf ? "keys not present in bluestacks.conf" : "bluestacks.conf is unavailable");
    }

    const auto propDpi = Prop(in, "ro.sf.lcd_density");
    const auto confDpi = Conf(in, "dpi");
    if (propDpi) {
        Add(r, "Display", "Density DPI", propDpi, "Android getprop (ro.sf.lcd_density)");
        if (confDpi && *confDpi != *propDpi) {
            r.warnings.push_back("DPI differs: Android reports " + *propDpi +
                                 ", bluestacks.conf has " + *confDpi);
        }
    } else if (confDpi) {
        Add(r, "Display", "Density DPI", confDpi, "bluestacks.conf (configured)");
    } else {
        Add(r, "Display", "Density DPI", std::nullopt, "n/a", "no source available");
    }

    // ---- Железо виртуальной машины ----
    const auto confRam = Conf(in, "ram");
    if (in.instance && in.instance->memoryMb) {
        const std::string vmRam = std::to_string(*in.instance->memoryMb);
        Add(r, "Hardware", "RAM", vmRam + " MB", "BstkVMMgr (VM setting)",
            "Memory allocated to the instance, not host usage");
        if (confRam && *confRam != vmRam) {
            r.warnings.push_back("RAM differs: VM setting " + vmRam + " MB, bluestacks.conf has " +
                                 *confRam + " MB");
        }
    } else if (confRam) {
        Add(r, "Hardware", "RAM", *confRam + " MB", "bluestacks.conf (configured)",
            "Memory allocated to the instance, not host usage");
    } else {
        Add(r, "Hardware", "RAM", std::nullopt, "n/a", "no source available");
    }

    const auto confCpus = Conf(in, "cpus");
    if (in.instance && in.instance->cpus) {
        const std::string vmCpus = std::to_string(*in.instance->cpus);
        Add(r, "Hardware", "CPU Cores", vmCpus, "BstkVMMgr (VM setting)",
            "Cores assigned to the instance");
        if (confCpus && *confCpus != vmCpus) {
            r.warnings.push_back("CPU core count differs: VM setting " + vmCpus +
                                 ", bluestacks.conf has " + *confCpus);
        }
    } else if (confCpus) {
        Add(r, "Hardware", "CPU Cores", confCpus, "bluestacks.conf (configured)",
            "Cores assigned to the instance");
    } else {
        Add(r, "Hardware", "CPU Cores", std::nullopt, "n/a", "no source available");
    }

    std::optional<std::string> hostRam;
    if (in.conf) {
        if (const auto v = in.conf->Get("bst.system_ram"); v && !v->empty()) {
            hostRam = *v + " MB";
        }
    }
    Add(r, "Hardware", "Host RAM", hostRam, hostRam ? "bluestacks.conf (bst.system_ram)" : "n/a",
        "As reported to BlueStacks");

    // ---- Графика ----
    const auto gles = Prop(in, "ro.opengles.version");
    if (gles) {
        Add(r, "Graphics", "OpenGL ES Version", FormatGlesVersion(*gles),
            "Android getprop (ro.opengles.version)");
    } else {
        Add(r, "Graphics", "OpenGL ES Version", std::nullopt, "n/a", "not reported by the device");
    }
    propItem("Graphics", "EGL Implementation", "ro.hardware.egl");
    Add(r, "Graphics", "GPU information", std::nullopt, "n/a",
        "Android reports only an emulated EGL implementation; the host GPU is not exposed through ADB");

    auto confItem = [&](const char* category, const char* name, const char* key,
                        const char* note) {
        const auto value = Conf(in, key);
        if (value) {
            Add(r, category, name, value, "bluestacks.conf (configured)", note);
        } else {
            Add(r, category, name, std::nullopt, "n/a",
                in.conf ? "key not present in bluestacks.conf" : "bluestacks.conf is unavailable");
        }
    };
    confItem("Graphics", "Graphics Engine", "graphics_engine", "Value as stored by BlueStacks");
    confItem("Graphics", "Graphics Renderer", "graphics_renderer", "Value as stored by BlueStacks");
    confItem("Graphics", "Vulkan Supported", "vulkan_supported", "1 = yes, 0 = no (as stored)");

    std::optional<std::string> dedicated;
    if (in.conf) {
        if (const auto v = in.conf->Get("bst.prefer_dedicated_gpu"); v && !v->empty()) {
            dedicated = *v;
        }
    }
    Add(r, "Graphics", "Prefer Dedicated GPU", dedicated,
        dedicated ? "bluestacks.conf (bst.prefer_dedicated_gpu)" : "n/a", "1 = yes, 0 = no (as stored)");

    // ---- Производительность ----
    confItem("Performance", "Max FPS", "max_fps", "Configured limit, not measured FPS");
    confItem("Performance", "High FPS Enabled", "enable_high_fps", "1 = yes, 0 = no (as stored)");

    // ---- Приложения ----
    if (in.apps) {
        Add(r, "Apps", "Installed Packages", std::to_string(in.apps->size()),
            "BlueStacks app cache (AppCache.json)",
            "May lag behind the real state of the device; adb package listing is not used");
    } else {
        Add(r, "Apps", "Installed Packages", std::nullopt, "n/a",
            in.appsError.empty() ? std::string("app list was not collected") : in.appsError);
    }

    // ---- Предупреждения ----
    if (!in.instance) {
        r.warnings.push_back("instance information is unavailable" +
                             (in.instanceError.empty() ? std::string() : ": " + in.instanceError));
    }
    if (!in.conf) {
        r.warnings.push_back("bluestacks.conf is unavailable" +
                             (in.confError.empty() ? std::string() : ": " + in.confError));
    }
    if (!in.apps) {
        r.warnings.push_back("installed app list is unavailable" +
                             (in.appsError.empty() ? std::string() : ": " + in.appsError));
    }
    if (!in.adbError.empty()) {
        r.warnings.push_back("ADB: " + in.adbError);
    }
    for (const auto& e : in.deviceErrors) {
        r.warnings.push_back("ADB property read failed: " + e);
    }
    return r;
}

}  // namespace adl::diagnostics