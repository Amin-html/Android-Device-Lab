#include "emulator/EmulatorManager.h"

#include <thread>
#include <utility>

#include "logging/Logger.h"

namespace adl::emulator {
namespace {

std::string Trim(const std::string& s) {
    std::size_t b = 0;
    std::size_t e = s.size();
    auto isSpace = [](char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; };
    while (b < e && isSpace(s[b])) {
        ++b;
    }
    while (e > b && isSpace(s[e - 1])) {
        --e;
    }
    return s.substr(b, e - b);
}

std::string Describe(const core::ProcessResult& r) {
    std::string text = r.message;
    std::string detail = Trim(r.stderrText);
    if (detail.empty()) {
        detail = Trim(r.stdoutText);
    }
    if (!detail.empty()) {
        if (detail.size() > 300) {
            detail.resize(300);
            detail += "...";
        }
        if (!text.empty()) {
            text += ": ";
        }
        text += detail;
    }
    return text.empty() ? std::string("unknown error") : text;
}

bool IsNameChar(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
           c == '_' || c == '-' || c == '.';
}

template <typename Predicate>
bool PollUntil(const WaitOptions& wait, Predicate done) {
    const auto deadline = std::chrono::steady_clock::now() + wait.timeout;
    for (;;) {
        if (done()) {
            return true;
        }
        if (std::chrono::steady_clock::now() >= deadline) {
            return false;
        }
        if (wait.pollInterval > std::chrono::milliseconds::zero()) {
            std::this_thread::sleep_for(wait.pollInterval);
        }
    }
}

}  // namespace

bool IsValidInstanceName(std::string_view name) {
    if (name.empty() || name.size() > 64 || name.front() == '-' || name.front() == '.') {
        return false;
    }
    for (const char c : name) {
        if (!IsNameChar(c)) {
            return false;
        }
    }
    return true;
}

EmulatorManager::EmulatorManager(BluestacksInstall install, VmCommandRunner runner,
                                 DetachedStarter starter, std::chrono::milliseconds timeout)
    : m_install(std::move(install)),
      m_runner(runner ? std::move(runner) : VmCommandRunner(&core::RunProcess)),
      m_starter(starter ? std::move(starter) : DetachedStarter(&core::StartDetached)),
      m_timeout(timeout) {}

core::ProcessResult EmulatorManager::Run(const std::vector<std::string>& args) const {
    if (m_install.vmManagerExe.empty()) {
        core::ProcessResult r;
        r.error = core::ProcessError::InvalidArgument;
        r.message = "BstkVMMgr.exe path is not set";
        return r;
    }
    core::ProcessOptions options;
    options.timeout = m_timeout;
    logging::GetLogger()->debug("BstkVMMgr {}", args.empty() ? std::string() : args.front());
    return m_runner(m_install.vmManagerExe, args, options);
}

InstanceInfo EmulatorManager::QueryInstance(const std::string& name) const {
    InstanceInfo instance;
    instance.name = name;
    if (!IsValidInstanceName(name)) {
        instance.error = "unsupported instance name";
        return instance;
    }
    const auto r = Run({"showvminfo", name, "--machinereadable"});
    if (!r.Ok()) {
        instance.error = Describe(r);
        return instance;
    }
    const auto info = ParseVmInfo(r.stdoutText);
    if (!info) {
        instance.error = "unrecognized showvminfo output";
        return instance;
    }
    instance.vmState = info->state;
    instance.running = (info->state == "running");
    instance.memoryMb = info->memoryMb;
    instance.cpus = info->cpus;
    instance.vramMb = info->vramMb;
    instance.adbHostPort = info->adbHostPort;
    if (info->adbHostPort) {
        instance.adbEndpoint = "127.0.0.1:" + std::to_string(*info->adbHostPort);
    }
    return instance;
}

EmulatorResult<std::vector<InstanceInfo>> EmulatorManager::ListInstances() const {
    EmulatorResult<std::vector<InstanceInfo>> out;
    const auto list = Run({"list", "vms"});
    if (!list.Ok()) {
        out.error = Describe(list);
        return out;
    }
    std::vector<InstanceInfo> instances;
    for (const auto& vm : ParseVmList(list.stdoutText)) {
        instances.push_back(QueryInstance(vm.name));
    }
    out.value = std::move(instances);
    return out;
}

EmulatorResult<InstanceInfo> EmulatorManager::GetInstance(const std::string& name) const {
    EmulatorResult<InstanceInfo> out;
    auto instance = QueryInstance(name);
    if (!instance.error.empty()) {
        out.error = instance.error;
        return out;
    }
    out.value = std::move(instance);
    return out;
}

EmulatorResult<StartResult> EmulatorManager::StartInstance(const std::string& name,
                                                           const WaitOptions& wait) const {
    EmulatorResult<StartResult> out;
    auto current = QueryInstance(name);
    if (!current.error.empty()) {
        out.error = current.error;
        return out;
    }
    if (current.running) {
        StartResult result;
        result.instance = std::move(current);
        result.alreadyRunning = true;
        out.value = std::move(result);
        return out;
    }
    if (m_install.playerExe.empty()) {
        out.error = "HD-Player.exe path is not set";
        return out;
    }

    const auto logger = logging::GetLogger();
    logger->info("Starting BlueStacks instance {}", name);
    const auto launched = m_starter(m_install.playerExe, {"--instance", name}, m_install.installDir);
    if (!launched.ok) {
        out.error = "failed to start HD-Player.exe: " + launched.error;
        return out;
    }

    InstanceInfo latest = current;
    const bool reached = PollUntil(wait, [&] {
        latest = QueryInstance(name);
        return latest.error.empty() && latest.running;
    });
    if (!reached) {
        out.error = "HD-Player.exe was started (pid " + std::to_string(launched.pid) +
                    ") but the VM did not reach the 'running' state within " +
                    std::to_string(wait.timeout.count()) + " ms";
        return out;
    }
    StartResult result;
    result.instance = std::move(latest);
    out.value = std::move(result);
    return out;
}

EmulatorStatus EmulatorManager::StopInstance(const std::string& name, StopMode mode,
                                             const WaitOptions& wait) const {
    const auto current = QueryInstance(name);
    if (!current.error.empty()) {
        return EmulatorStatus::Failure(current.error);
    }
    if (!current.running) {
        return EmulatorStatus::Success();  // уже остановлен
    }

    const char* action = (mode == StopMode::Force) ? "poweroff" : "acpipowerbutton";
    logging::GetLogger()->info("Stopping BlueStacks instance {} ({})", name, action);
    const auto r = Run({"controlvm", name, action});
    if (!r.Ok()) {
        return EmulatorStatus::Failure(Describe(r));
    }

    const bool stopped = PollUntil(wait, [&] {
        const auto state = QueryInstance(name);
        return state.error.empty() && !state.running;
    });
    if (!stopped) {
        std::string message = "the instance is still running after " +
                              std::to_string(wait.timeout.count()) + " ms";
        if (mode == StopMode::Graceful) {
            message +=
                "; the guest may have ignored the ACPI power button (use the force option to "
                "power off, unsaved data may be lost)";
        }
        return EmulatorStatus::Failure(message);
    }
    return EmulatorStatus::Success();
}

}  // namespace adl::emulator