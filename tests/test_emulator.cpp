#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <vector>

#include "emulator/BluestacksInstall.h"
#include "emulator/EmulatorManager.h"
#include "emulator/VmInfoParsers.h"

using namespace adl::emulator;
using adl::core::ProcessOptions;
using adl::core::ProcessResult;
namespace fs = std::filesystem;

namespace {

const char* kRunningVm =
    "name=\"Tiramisu64\"\r\n"
    "memory=24448\r\n"
    "vram=12\r\n"
    "cpus=8\r\n"
    "VMState=\"running\"\r\n"
    "VMStateChangeTime=\"2026-11-21T15:40:27.183000000\"\r\n"
    "nic1=\"nat\"\r\n"
    "nictype1=\"virtio\"\r\n"
    "Forwarding(0)=\"tcp_5555_5555,tcp,127.0.0.1,5555,,5555\"\r\n"
    "nic2=\"none\"\r\n";

std::string Join(const std::vector<std::string>& args) {
    std::string s;
    for (const auto& a : args) {
        if (!s.empty()) {
            s += ' ';
        }
        s += a;
    }
    return s;
}

ProcessResult Out(std::string text) {
    ProcessResult r;
    r.stdoutText = std::move(text);
    return r;
}

ProcessResult Failed(unsigned long code, std::string err) {
    ProcessResult r;
    r.exitCode = code;
    r.stderrText = std::move(err);
    r.message = "process exited with code " + std::to_string(code);
    return r;
}

struct FakeVm {
    std::map<std::string, ProcessResult> responses;
    std::vector<std::string> calls;

    VmCommandRunner Runner() {
        return [this](const fs::path&, const std::vector<std::string>& args,
                      const ProcessOptions&) {
            const std::string key = Join(args);
            calls.push_back(key);
            const auto it = responses.find(key);
            if (it != responses.end()) {
                return it->second;
            }
            return Failed(1, "unexpected command: " + key);
        };
    }
};

BluestacksInstall MakeInstall() {
    BluestacksInstall install;
    install.vmManagerExe = "BstkVMMgr.exe";
    return install;
}

struct TempDir {
    fs::path path;
    explicit TempDir(const char* name) : path(fs::temp_directory_path() / name) {
        fs::remove_all(path);
        fs::create_directories(path);
    }
    ~TempDir() {
        std::error_code ec;
        fs::remove_all(path, ec);
    }
};

}  // namespace

TEST(VmInfoParsers, VmList) {
    const auto vms = ParseVmList(
        "\"Tiramisu64\" {4f5043cc-b390-4838-afdc-17b914a1d491}\r\n"
        "garbage line\r\n"
        "\"Other\" {11111111-2222-3333-4444-555555555555}\r\n");
    ASSERT_EQ(vms.size(), 2u);
    EXPECT_EQ(vms[0].name, "Tiramisu64");
    EXPECT_EQ(vms[0].uuid, "4f5043cc-b390-4838-afdc-17b914a1d491");
    EXPECT_EQ(vms[1].name, "Other");
    EXPECT_TRUE(ParseVmList("").empty());
}

TEST(VmInfoParsers, RunningVmFromRealOutput) {
    const auto info = ParseVmInfo(kRunningVm);
    ASSERT_TRUE(info.has_value());
    EXPECT_EQ(info->name, "Tiramisu64");
    EXPECT_EQ(info->state, "running");
    EXPECT_EQ(info->memoryMb, 24448u);
    EXPECT_EQ(info->cpus, 8u);
    EXPECT_EQ(info->vramMb, 12u);
    EXPECT_EQ(info->adbHostPort, 5555);
}

TEST(VmInfoParsers, NoAdbForwardingMeansUnknownPort) {
    const auto info = ParseVmInfo("name=\"A\"\r\nVMState=\"poweroff\"\r\n");
    ASSERT_TRUE(info.has_value());
    EXPECT_EQ(info->state, "poweroff");
    EXPECT_FALSE(info->adbHostPort.has_value());
}

TEST(VmInfoParsers, IgnoresForwardingForOtherPortsAndProtocols) {
    const auto info = ParseVmInfo(
        "name=\"A\"\r\n"
        "Forwarding(0)=\"r1,tcp,127.0.0.1,8080,,80\"\r\n"
        "Forwarding(1)=\"r2,udp,127.0.0.1,5556,,5555\"\r\n"
        "Forwarding(2)=\"r3,tcp,127.0.0.1,5557,,5555\"\r\n");
    ASSERT_TRUE(info.has_value());
    EXPECT_EQ(info->adbHostPort, 5557);
}

TEST(VmInfoParsers, MissingNameIsRejected) {
    EXPECT_FALSE(ParseVmInfo("memory=1\r\n").has_value());
    EXPECT_FALSE(ParseVmInfo("").has_value());
}

TEST(BluestacksInstall, ReportsMissingDirectory) {
    const auto r = InspectBluestacksDir("C:\\definitely\\not\\here");
    EXPECT_FALSE(r.Ok());
    EXPECT_EQ(r.problems.size(), 3u);
    EXPECT_FALSE(InspectBluestacksDir("").Ok());
}

TEST(BluestacksInstall, AcceptsDirectoryWithRequiredFiles) {
    TempDir dir("adl_test_bs_install");
    for (const char* f : {"HD-Player.exe", "BstkVMMgr.exe", "HD-Adb.exe"}) {
        std::ofstream(dir.path / f).put('x');
    }
    const auto r = InspectBluestacksDir(dir.path, "5.22");
    ASSERT_TRUE(r.Ok());
    EXPECT_EQ(r.install->version, "5.22");
    EXPECT_TRUE(r.problems.empty());
}

TEST(EmulatorManager, InstanceNameValidation) {
    EXPECT_TRUE(IsValidInstanceName("Tiramisu64"));
    EXPECT_TRUE(IsValidInstanceName("Pie64_1"));
    EXPECT_FALSE(IsValidInstanceName(""));
    EXPECT_FALSE(IsValidInstanceName("-x"));
    EXPECT_FALSE(IsValidInstanceName("a b"));
    EXPECT_FALSE(IsValidInstanceName("a;calc"));
}

TEST(EmulatorManager, ListsInstancesWithDetails) {
    FakeVm fake;
    fake.responses["list vms"] =
        Out("\"Tiramisu64\" {4f5043cc-b390-4838-afdc-17b914a1d491}\r\n"
            "\"Other\" {11111111-2222-3333-4444-555555555555}\r\n");
    fake.responses["showvminfo Tiramisu64 --machinereadable"] = Out(kRunningVm);
    fake.responses["showvminfo Other --machinereadable"] = Failed(1, "could not find the machine");
    EmulatorManager manager(MakeInstall(), fake.Runner());

    const auto r = manager.ListInstances();
    ASSERT_TRUE(r.Ok());
    ASSERT_EQ(r.value->size(), 2u);

    const auto& a = (*r.value)[0];
    EXPECT_EQ(a.name, "Tiramisu64");
    EXPECT_TRUE(a.running);
    EXPECT_EQ(a.adbEndpoint, "127.0.0.1:5555");
    EXPECT_EQ(a.cpus, 8u);
    EXPECT_TRUE(a.error.empty());

    const auto& b = (*r.value)[1];
    EXPECT_FALSE(b.running);
    EXPECT_FALSE(b.error.empty());
}

TEST(EmulatorManager, StoppedVmIsNotRunning) {
    FakeVm fake;
    fake.responses["showvminfo Tiramisu64 --machinereadable"] =
        Out("name=\"Tiramisu64\"\r\nVMState=\"poweroff\"\r\n");
    EmulatorManager manager(MakeInstall(), fake.Runner());
    const auto r = manager.GetInstance("Tiramisu64");
    ASSERT_TRUE(r.Ok());
    EXPECT_FALSE(r.value->running);
    EXPECT_EQ(r.value->vmState, "poweroff");
}

TEST(EmulatorManager, ListFailureIsReported) {
    FakeVm fake;
    fake.responses["list vms"] = Failed(1, "service unavailable");
    EmulatorManager manager(MakeInstall(), fake.Runner());
    const auto r = manager.ListInstances();
    EXPECT_FALSE(r.Ok());
    EXPECT_NE(r.error.find("service unavailable"), std::string::npos);
}

TEST(EmulatorManager, InvalidNameIsRejectedWithoutRunning) {
    FakeVm fake;
    EmulatorManager manager(MakeInstall(), fake.Runner());
    EXPECT_FALSE(manager.GetInstance("a;calc").Ok());
    EXPECT_FALSE(manager.GetInstance("").Ok());
    EXPECT_TRUE(fake.calls.empty());
}

TEST(EmulatorManager, MissingVmManagerPathIsReported) {
    EmulatorManager manager(BluestacksInstall{});
    const auto r = manager.ListInstances();
    EXPECT_FALSE(r.Ok());
    EXPECT_FALSE(r.error.empty());
}