#include "launcher/GameLauncher.h"

#include <algorithm>
#include <cctype>
#include <utility>

#include "adb/Validation.h"
#include "core/ProcessLauncher.h"

namespace adl::launcher {
namespace {

std::string ToLower(std::string_view s) {
    std::string out(s);
    std::transform(out.begin(), out.end(), out.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return out;
}

std::string Trim(std::string_view s) {
    std::size_t b = 0;
    std::size_t e = s.size();
    while (b < e && std::isspace(static_cast<unsigned char>(s[b]))) {
        ++b;
    }
    while (e > b && std::isspace(static_cast<unsigned char>(s[e - 1]))) {
        --e;
    }
    return std::string(s.substr(b, e - b));
}

LaunchStatus Fail(std::string message) {
    LaunchStatus status;
    status.message = std::move(message);
    return status;
}

}  // namespace

const std::vector<std::string>& FreeFirePackages() {
    static const std::vector<std::string> packages = {"com.dts.freefireth", "com.dts.freefiremax"};
    return packages;
}

std::vector<diagnostics::InstalledApp> SearchApps(const std::vector<diagnostics::InstalledApp>& apps,
                                                  std::string_view query) {
    const std::string needle = ToLower(Trim(query));
    if (needle.empty()) {
        return apps;
    }
    std::vector<diagnostics::InstalledApp> result;
    for (const auto& app : apps) {
        if (ToLower(app.label).find(needle) != std::string::npos ||
            ToLower(app.package).find(needle) != std::string::npos) {
            result.push_back(app);
        }
    }
    return result;
}

std::vector<diagnostics::InstalledApp> FindFreeFire(const std::vector<diagnostics::InstalledApp>& apps) {
    std::vector<diagnostics::InstalledApp> result;
    for (const auto& app : apps) {
        const auto& known = FreeFirePackages();
        if (std::find(known.begin(), known.end(), app.package) != known.end()) {
            result.push_back(app);
        }
    }
    return result;
}

GameLauncher::GameLauncher(emulator::BluestacksInstall install, emulator::DetachedStarter starter)
    : m_install(std::move(install)),
      m_starter(starter ? std::move(starter) : emulator::DetachedStarter(&core::StartDetached)) {}

LaunchStatus GameLauncher::Launch(const emulator::InstanceInfo& instance, const std::string& package,
                                  const std::vector<diagnostics::InstalledApp>& catalog) const {
    if (!emulator::IsValidInstanceName(instance.name)) {
        return Fail("unsupported instance name");
    }
    if (!adb::IsValidPackageName(package)) {
        return Fail("invalid package name");
    }
    if (!instance.running) {
        return Fail("the instance is not running; start it first");
    }
    const bool known = std::any_of(catalog.begin(), catalog.end(),
                                   [&](const diagnostics::InstalledApp& a) { return a.package == package; });
    if (!known) {
        return Fail("the package is not in the BlueStacks app list for this instance");
    }
    if (m_install.playerExe.empty()) {
        return Fail("HD-Player.exe path is not set");
    }

    // Единственное место, где задаётся команда запуска (формат подтверждён только из сторонних источников).
    const std::vector<std::string> args = {"--instance", instance.name, "--cmd", "launchAppWithBsx",
                                           "--package", package};
    const auto launched = m_starter(m_install.playerExe, args, m_install.installDir);
    if (!launched.ok) {
        return Fail("failed to start HD-Player.exe: " + launched.error);
    }
    LaunchStatus status;
    status.ok = true;
    status.pid = launched.pid;
    status.message =
        "launch command sent to BlueStacks; the result inside Android is not confirmed (no app state source)";
    return status;
}

}  // namespace adl::launcher