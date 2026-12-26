#include "adb/AdbClient.h"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <string_view>
#include <system_error>
#include <utility>

#include "adb/Validation.h"
#include "logging/Logger.h"

namespace adl::adb {
namespace {

std::string ToLower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

std::string Truncate(std::string s, std::size_t max = 300) {
    if (s.size() > max) {
        s.resize(max);
        s += "...";
    }
    return s;
}

std::string Describe(const core::ProcessResult& r) {
    std::string text = r.message;
    std::string detail = Trim(r.stderrText);
    if (detail.empty()) {
        detail = Trim(r.stdoutText);
    }
    if (!detail.empty()) {
        if (!text.empty()) {
            text += ": ";
        }
        text += Truncate(std::move(detail));
    }
    return text.empty() ? std::string("unknown error") : text;
}

bool IsValidPropName(std::string_view s) {
    if (s.empty() || s.size() > 64) {
        return false;
    }
    for (const char c : s) {
        const bool ok = detail::IsAlpha(c) || detail::IsDigit(c) || c == '.' || c == '_' || c == '-';
        if (!ok) {
            return false;
        }
    }
    return true;
}

// host:port, host из букв/цифр/'.'/'-' (не начинается с '-'), порт 1..65535.
bool IsValidEndpoint(const std::string& s) {
    const auto colon = s.rfind(':');
    if (colon == std::string::npos || colon == 0 || colon + 1 >= s.size()) {
        return false;
    }
    const std::string host = s.substr(0, colon);
    const std::string port = s.substr(colon + 1);
    if (host.front() == '-' || host.size() > 253 || port.size() > 5) {
        return false;
    }
    for (const char c : host) {
        if (!(detail::IsAlpha(c) || detail::IsDigit(c) || c == '.' || c == '-')) {
            return false;
        }
    }
    int value = 0;
    for (const char c : port) {
        if (!detail::IsDigit(c)) {
            return false;
        }
        value = value * 10 + (c - '0');
    }
    return value >= 1 && value <= 65535;
}

std::optional<int> ToInt(const std::string& s) {
    int v = 0;
    const auto [ptr, ec] = std::from_chars(s.data(), s.data() + s.size(), v);
    if (ec != std::errc() || ptr != s.data() + s.size()) {
        return std::nullopt;
    }
    return v;
}

struct CpuInfo {
    int cores = 0;
    std::string model;
};

// Разбор /proc/cpuinfo: число строк "processor" и первая строка "model name" / "Hardware".
CpuInfo ParseCpuInfo(const std::string& text) {
    CpuInfo info;
    std::size_t start = 0;
    while (start <= text.size()) {
        const auto end = text.find('\n', start);
        const std::size_t stop = (end == std::string::npos) ? text.size() : end;
        const std::string line = text.substr(start, stop - start);
        const auto colon = line.find(':');
        if (colon != std::string::npos) {
            const std::string key = Trim(std::string_view(line).substr(0, colon));
            const std::string value = Trim(std::string_view(line).substr(colon + 1));
            if (key == "processor") {
                ++info.cores;
            } else if (info.model.empty() && (key == "model name" || key == "Hardware")) {
                info.model = value;
            }
        }
        if (end == std::string::npos) {
            break;
        }
        start = end + 1;
    }
    return info;
}

}  // namespace

AdbClient::AdbClient(std::filesystem::path adbPath, CommandRunner runner,
                     std::chrono::milliseconds timeout)
    : m_adbPath(std::move(adbPath)),
      m_runner(runner ? std::move(runner) : CommandRunner(&core::RunProcess)),
      m_timeout(timeout) {}

core::ProcessResult AdbClient::Run(const std::vector<std::string>& args,
                                   std::chrono::milliseconds timeout) const {
    if (m_adbPath.empty()) {
        core::ProcessResult r;
        r.error = core::ProcessError::InvalidArgument;
        r.message = "ADB path is not set";
        return r;
    }
    core::ProcessOptions options;
    options.timeout = timeout;

    std::string joined;
    for (const auto& a : args) {
        if (!joined.empty()) {
            joined += ' ';
        }
        joined += a;
    }
    const auto logger = logging::GetLogger();
    logger->debug("adb {}", joined);
    auto result = m_runner(m_adbPath, args, options);
    logger->debug("adb finished: error={} exit={}", static_cast<int>(result.error),
                  result.exitCode);
    return result;
}

AdbResult<std::string> AdbClient::RunText(const std::vector<std::string>& args,
                                          std::chrono::milliseconds timeout) const {
    const auto r = Run(args, timeout);
    AdbResult<std::string> out;
    if (!r.Ok()) {
        out.error = Describe(r);
        return out;
    }
    out.value = r.stdoutText;
    return out;
}

AdbResult<std::string> AdbClient::Shell(const std::string& serial,
                                        const std::vector<std::string>& command) const {
    if (!IsValidSerial(serial)) {
        AdbResult<std::string> r;
        r.error = "invalid device serial";
        return r;
    }
    std::vector<std::string> args{"-s", serial, "shell"};
    args.insert(args.end(), command.begin(), command.end());
    return RunText(args, m_timeout);
}

AdbResult<std::string> AdbClient::Version() const {
    auto r = RunText({"version"}, m_timeout);
    if (r.Ok()) {
        r.value = Trim(*r.value);
    }
    return r;
}

AdbStatus AdbClient::StartServer() const {
    const auto r = Run({"start-server"}, std::chrono::seconds(20));
    return r.Ok() ? AdbStatus::Success() : AdbStatus::Failure(Describe(r));
}

AdbResult<std::vector<AdbDevice>> AdbClient::Devices() const {
    AdbResult<std::vector<AdbDevice>> out;
    const auto r = RunText({"devices", "-l"}, m_timeout);
    if (!r.Ok()) {
        out.error = r.error;
        return out;
    }
    out.value = ParseDevices(*r.value);
    return out;
}

AdbStatus AdbClient::Connect(const std::string& endpoint) const {
    if (!IsValidEndpoint(endpoint)) {
        return AdbStatus::Failure("invalid endpoint (expected host:port)");
    }
    const auto r = Run({"connect", endpoint}, m_timeout);
    if (r.error != core::ProcessError::None) {
        return AdbStatus::Failure(Describe(r));
    }
    // adb connect может вернуть код 0 даже при неудаче: смотрим на текст.
    const std::string text = Trim(r.stdoutText + "\n" + r.stderrText);
    const std::string lower = ToLower(text);
    for (const char* bad : {"cannot connect", "failed to connect", "unable to connect"}) {
        if (lower.find(bad) != std::string::npos) {
            return AdbStatus::Failure(Truncate(text));
        }
    }
    if (lower.find("connected to") != std::string::npos) {
        return AdbStatus::Success();
    }
    if (r.exitCode != 0) {
        return AdbStatus::Failure(Describe(r));
    }
    return AdbStatus::Failure("unexpected output from 'adb connect': " + Truncate(text));
}

AdbResult<bool> AdbClient::IsDeviceOnline(const std::string& serial) const {
    AdbResult<bool> out;
    const auto devices = Devices();
    if (!devices.Ok()) {
        out.error = devices.error;
        return out;
    }
    out.value = std::any_of(devices.value->begin(), devices.value->end(),
                            [&](const AdbDevice& d) { return d.serial == serial && d.IsOnline(); });
    return out;
}

AdbResult<std::string> AdbClient::GetProp(const std::string& serial,
                                          const std::string& name) const {
    if (!IsValidPropName(name)) {
        AdbResult<std::string> r;
        r.error = "invalid property name";
        return r;
    }
    auto r = Shell(serial, {"getprop", name});
    if (r.Ok()) {
        r.value = Trim(*r.value);
    }
    return r;
}

DeviceInfo AdbClient::GetDeviceInfo(const std::string& serial) const {
    DeviceInfo info;
    info.serial = serial;

    auto prop = [&](const char* name) -> std::optional<std::string> {
        const auto r = GetProp(serial, name);
        if (!r.Ok()) {
            info.errors.push_back(std::string(name) + ": " + r.error);
            return std::nullopt;
        }
        if (r.value->empty()) {
            return std::nullopt;
        }
        return *r.value;
    };
    auto shellText = [&](const char* label,
                         const std::vector<std::string>& command) -> std::optional<std::string> {
        const auto r = Shell(serial, command);
        if (!r.Ok()) {
            info.errors.push_back(std::string(label) + ": " + r.error);
            return std::nullopt;
        }
        return *r.value;
    };

    info.androidVersion = prop("ro.build.version.release");
    if (!info.errors.empty()) {
        return info;  // устройство недоступно: остальные запросы не имеют смысла
    }

    if (const auto sdk = prop("ro.build.version.sdk")) {
        info.apiLevel = ToInt(*sdk);
        if (!info.apiLevel) {
            info.errors.push_back("ro.build.version.sdk: not a number");
        }
    }
    info.manufacturer = prop("ro.product.manufacturer");
    info.model = prop("ro.product.model");
    info.fingerprint = prop("ro.build.fingerprint");
    info.cpuAbi = prop("ro.product.cpu.abi");

    if (const auto out = shellText("wm size", {"wm", "size"})) {
        info.screen = ParseWmSize(*out);
        if (!info.screen) {
            info.errors.push_back("wm size: unrecognized output");
        }
    }
    if (const auto out = shellText("wm density", {"wm", "density"})) {
        info.densityDpi = ParseWmDensity(*out);
        if (!info.densityDpi) {
            info.errors.push_back("wm density: unrecognized output");
        }
    }
    if (const auto out = shellText("meminfo", {"cat", "/proc/meminfo"})) {
        info.memTotalKb = ParseMemTotalKb(*out);
        if (!info.memTotalKb) {
            info.errors.push_back("meminfo: MemTotal not found");
        }
    }
    if (const auto out = shellText("cpuinfo", {"cat", "/proc/cpuinfo"})) {
        const CpuInfo cpu = ParseCpuInfo(*out);
        if (cpu.cores > 0) {
            info.cpuCores = cpu.cores;
        }
        if (!cpu.model.empty()) {
            info.cpuModel = cpu.model;
        }
        if (cpu.cores == 0 && cpu.model.empty()) {
            info.errors.push_back("cpuinfo: unrecognized output");
        }
    }
    return info;
}

AdbResult<std::vector<std::string>> AdbClient::ListPackages(const std::string& serial,
                                                            bool thirdPartyOnly) const {
    AdbResult<std::vector<std::string>> out;
    std::vector<std::string> command{"pm", "list", "packages"};
    if (thirdPartyOnly) {
        command.push_back("-3");
    }
    const auto r = Shell(serial, command);
    if (!r.Ok()) {
        out.error = r.error;
        return out;
    }
    out.value = ParsePackageList(*r.value);
    return out;
}

AdbStatus AdbClient::LaunchApp(const std::string& serial, const std::string& packageName) const {
    if (!IsValidPackageName(packageName)) {
        return AdbStatus::Failure("invalid package name");
    }
    const auto r = Shell(serial, {"monkey", "-p", packageName, "-c",
                                  "android.intent.category.LAUNCHER", "1"});
    if (!r.Ok()) {
        return AdbStatus::Failure(r.error);
    }
    const std::string lower = ToLower(*r.value);
    if (lower.find("monkey aborted") != std::string::npos ||
        lower.find("events injected: 1") == std::string::npos) {
        return AdbStatus::Failure("app was not launched: " + Truncate(Trim(*r.value)));
    }
    return AdbStatus::Success();
}

AdbResult<bool> AdbClient::IsAppRunning(const std::string& serial,
                                        const std::string& packageName) const {
    AdbResult<bool> out;
    if (!IsValidSerial(serial) || !IsValidPackageName(packageName)) {
        out.error = "invalid serial or package name";
        return out;
    }
    const auto r = Run({"-s", serial, "shell", "pidof", packageName}, m_timeout);
    const bool silent = Trim(r.stdoutText).empty() && Trim(r.stderrText).empty();
    // pidof возвращает 1 без вывода, если процесса нет.
    if (r.error == core::ProcessError::None && silent && r.exitCode <= 1) {
        out.value = false;
    } else if (r.Ok() && Trim(r.stdoutText).find_first_not_of("0123456789 ") == std::string::npos) {
        out.value = true;
    } else {
        out.error = Describe(r);
    }
    return out;
}

// Команды, которые при успехе ничего не печатают: любой вывод считается ошибкой.
AdbStatus AdbClient::RunQuiet(const std::string& serial,
                              const std::vector<std::string>& command) const {
    const auto r = Shell(serial, command);
    if (!r.Ok()) {
        return AdbStatus::Failure(r.error);
    }
    const std::string text = Trim(*r.value);
    return text.empty() ? AdbStatus::Success() : AdbStatus::Failure(Truncate(text));
}

AdbStatus AdbClient::ForceStopApp(const std::string& serial, const std::string& packageName) const {
    if (!IsValidPackageName(packageName)) {
        return AdbStatus::Failure("invalid package name");
    }
    return RunQuiet(serial, {"am", "force-stop", packageName});
}

AdbResult<std::string> AdbClient::WmSizeRaw(const std::string& serial) const {
    return Shell(serial, {"wm", "size"});
}

AdbResult<std::string> AdbClient::WmDensityRaw(const std::string& serial) const {
    return Shell(serial, {"wm", "density"});
}

AdbResult<std::string> AdbClient::GetSystemSetting(const std::string& serial,
                                                   const std::string& key) const {
    if (!IsValidPropName(key)) {
        AdbResult<std::string> r;
        r.error = "invalid setting name";
        return r;
    }
    auto r = Shell(serial, {"settings", "get", "system", key});
    if (r.Ok()) {
        r.value = Trim(*r.value);
    }
    return r;
}

AdbStatus AdbClient::PutSystemSetting(const std::string& serial, const std::string& key,
                                      int value) const {
    if (!IsValidPropName(key)) {
        return AdbStatus::Failure("invalid setting name");
    }
    return RunQuiet(serial, {"settings", "put", "system", key, std::to_string(value)});
}

AdbStatus AdbClient::SetDisplaySize(const std::string& serial,
                                    std::optional<ScreenSize> size) const {
    if (size && (size->width <= 0 || size->height <= 0)) {
        return AdbStatus::Failure("invalid screen size");
    }
    const std::string arg =
        size ? std::to_string(size->width) + "x" + std::to_string(size->height) : "reset";
    return RunQuiet(serial, {"wm", "size", arg});
}

AdbStatus AdbClient::SetDensity(const std::string& serial, std::optional<int> dpi) const {
    if (dpi && *dpi <= 0) {
        return AdbStatus::Failure("invalid density");
    }
    return RunQuiet(serial, {"wm", "density", dpi ? std::to_string(*dpi) : "reset"});
}

}  // namespace adl::adb