#include "emulator/EmulatorManager.h"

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
                                 std::chrono::milliseconds timeout)
    : m_install(std::move(install)),
      m_runner(runner ? std::move(runner) : VmCommandRunner(&core::RunProcess)),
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
    const auto logger = logging::GetLogger();
    logger->debug("BstkVMMgr {}", args.empty() ? std::string() : args.front());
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

}  // namespace adl::emulator