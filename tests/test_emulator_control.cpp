#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <string>
#include <vector>

#include "emulator/EmulatorManager.h"

using namespace adl::emulator;
using adl::core::LaunchResult;
using adl::core::ProcessOptions;
using adl::core::ProcessResult;
namespace fs = std::filesystem;

namespace {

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

struct ScriptedVm {
    std::vector<std::string> states;     // последовательные значения VMState для showvminfo
    std::size_t next = 0;
    std::vector<std::string> calls;      // команды BstkVMMgr
    std::vector<std::string> launches;   // аргументы запуска HD-Player
    bool launchOk = true;
    bool controlFails = false;

    VmCommandRunner Runner() {
        return [this](const fs::path&, const std::vector<std::string>& args,
                      const ProcessOptions&) {
            calls.push_back(Join(args));
            ProcessResult r;
            if (!args.empty() && args[0] == "showvminfo") {
                const std::string state =
                    states.empty() ? std::string("poweroff") : states[std::min(next, states.size() - 1)];
                ++next;
                r.stdoutText = "name=\"Tiramisu64\"\r\nVMState=\"" + state +
                               "\"\r\nForwarding(0)=\"tcp_5555_5555,tcp,127.0.0.1,5555,,5555\"\r\n";
            } else if (!args.empty() && args[0] == "controlvm" && controlFails) {
                r.exitCode = 1;
                r.stderrText = "VBOX_E_INVALID_VM_STATE";
                r.message = "process exited with code 1";
            }
            return r;
        };
    }

    DetachedStarter Starter() {
        return [this](const fs::path&, const std::vector<std::string>& args, const fs::path&) {
            launches.push_back(Join(args));
            LaunchResult r;
            r.ok = launchOk;
            r.pid = launchOk ? 4242u : 0u;
            if (!launchOk) {
                r.error = "access denied";
            }
            return r;
        };
    }

    bool Called(const std::string& command) const {
        return std::find(calls.begin(), calls.end(), command) != calls.end();
    }
};

BluestacksInstall MakeInstall() {
    BluestacksInstall install;
    install.installDir = "C:\\bs";
    install.playerExe = "C:\\bs\\HD-Player.exe";
    install.vmManagerExe = "C:\\bs\\BstkVMMgr.exe";
    return install;
}

WaitOptions Fast(int ms) {
    WaitOptions w;
    w.timeout = std::chrono::milliseconds(ms);
    w.pollInterval = std::chrono::milliseconds(1);
    return w;
}

}  // namespace

TEST(EmulatorControl, StartDoesNothingWhenAlreadyRunning) {
    ScriptedVm vm;
    vm.states = {"running"};
    EmulatorManager manager(MakeInstall(), vm.Runner(), vm.Starter());
    const auto r = manager.StartInstance("Tiramisu64", Fast(500));
    ASSERT_TRUE(r.Ok());
    EXPECT_TRUE(r.value->alreadyRunning);
    EXPECT_TRUE(vm.launches.empty());
}

TEST(EmulatorControl, StartLaunchesPlayerAndWaitsForRunningState) {
    ScriptedVm vm;
    vm.states = {"poweroff", "poweroff", "running"};
    EmulatorManager manager(MakeInstall(), vm.Runner(), vm.Starter());
    const auto r = manager.StartInstance("Tiramisu64", Fast(2000));
    ASSERT_TRUE(r.Ok()) << r.error;
    EXPECT_FALSE(r.value->alreadyRunning);
    EXPECT_TRUE(r.value->instance.running);
    EXPECT_EQ(r.value->instance.adbEndpoint, "127.0.0.1:5555");
    ASSERT_EQ(vm.launches.size(), 1u);
    EXPECT_EQ(vm.launches[0], "--instance Tiramisu64");
}

TEST(EmulatorControl, StartReportsLauncherFailure) {
    ScriptedVm vm;
    vm.states = {"poweroff"};
    vm.launchOk = false;
    EmulatorManager manager(MakeInstall(), vm.Runner(), vm.Starter());
    const auto r = manager.StartInstance("Tiramisu64", Fast(100));
    EXPECT_FALSE(r.Ok());
    EXPECT_NE(r.error.find("access denied"), std::string::npos);
}

TEST(EmulatorControl, StartTimesOutWhenVmNeverRuns) {
    ScriptedVm vm;
    vm.states = {"poweroff"};
    EmulatorManager manager(MakeInstall(), vm.Runner(), vm.Starter());
    const auto r = manager.StartInstance("Tiramisu64", Fast(30));
    EXPECT_FALSE(r.Ok());
    EXPECT_NE(r.error.find("did not reach"), std::string::npos);
    EXPECT_EQ(vm.launches.size(), 1u);
}

TEST(EmulatorControl, StartRejectsInvalidNameWithoutRunningAnything) {
    ScriptedVm vm;
    EmulatorManager manager(MakeInstall(), vm.Runner(), vm.Starter());
    EXPECT_FALSE(manager.StartInstance("a;calc", Fast(10)).Ok());
    EXPECT_TRUE(vm.calls.empty());
    EXPECT_TRUE(vm.launches.empty());
}

TEST(EmulatorControl, GracefulStopUsesAcpiPowerButton) {
    ScriptedVm vm;
    vm.states = {"running", "running", "poweroff"};
    EmulatorManager manager(MakeInstall(), vm.Runner(), vm.Starter());
    const auto s = manager.StopInstance("Tiramisu64", StopMode::Graceful, Fast(2000));
    EXPECT_TRUE(s.ok) << s.error;
    EXPECT_TRUE(vm.Called("controlvm Tiramisu64 acpipowerbutton"));
    EXPECT_FALSE(vm.Called("controlvm Tiramisu64 poweroff"));
}

TEST(EmulatorControl, GracefulStopTimeoutDoesNotEscalateToPowerOff) {
    ScriptedVm vm;
    vm.states = {"running"};
    EmulatorManager manager(MakeInstall(), vm.Runner(), vm.Starter());
    const auto s = manager.StopInstance("Tiramisu64", StopMode::Graceful, Fast(30));
    EXPECT_FALSE(s.ok);
    EXPECT_NE(s.error.find("force"), std::string::npos);
    EXPECT_FALSE(vm.Called("controlvm Tiramisu64 poweroff"));
}

TEST(EmulatorControl, ForceStopUsesPowerOff) {
    ScriptedVm vm;
    vm.states = {"running", "poweroff"};
    EmulatorManager manager(MakeInstall(), vm.Runner(), vm.Starter());
    const auto s = manager.StopInstance("Tiramisu64", StopMode::Force, Fast(2000));
    EXPECT_TRUE(s.ok) << s.error;
    EXPECT_TRUE(vm.Called("controlvm Tiramisu64 poweroff"));
}

TEST(EmulatorControl, StopIsNoOpWhenAlreadyStopped) {
    ScriptedVm vm;
    vm.states = {"poweroff"};
    EmulatorManager manager(MakeInstall(), vm.Runner(), vm.Starter());
    EXPECT_TRUE(manager.StopInstance("Tiramisu64").ok);
    EXPECT_FALSE(vm.Called("controlvm Tiramisu64 acpipowerbutton"));
    EXPECT_FALSE(vm.Called("controlvm Tiramisu64 poweroff"));
}

TEST(EmulatorControl, StopReportsControlCommandFailure) {
    ScriptedVm vm;
    vm.states = {"running"};
    vm.controlFails = true;
    EmulatorManager manager(MakeInstall(), vm.Runner(), vm.Starter());
    const auto s = manager.StopInstance("Tiramisu64", StopMode::Graceful, Fast(50));
    EXPECT_FALSE(s.ok);
    EXPECT_NE(s.error.find("VBOX_E_INVALID_VM_STATE"), std::string::npos);
}