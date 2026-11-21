#include <gtest/gtest.h>

#include <filesystem>
#include <map>
#include <string>
#include <vector>

#include "adb/AdbClient.h"

using namespace adl::adb;
using adl::core::ProcessOptions;
using adl::core::ProcessResult;
namespace fs = std::filesystem;

namespace {

constexpr const char* kSerial = "127.0.0.1:5555";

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

struct FakeAdb {
    std::map<std::string, ProcessResult> responses;
    std::vector<std::string> calls;

    CommandRunner Runner() {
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

    void Set(const std::string& args, ProcessResult r) { responses[args] = std::move(r); }
    void Shell(const std::string& command, std::string out) {
        responses[std::string("-s ") + kSerial + " shell " + command] = Out(std::move(out));
    }
};

void AddFullDevice(FakeAdb& fake) {
    fake.Shell("getprop ro.build.version.release", "11\r\n");
    fake.Shell("getprop ro.build.version.sdk", "30\r\n");
    fake.Shell("getprop ro.product.manufacturer", "samsung\r\n");
    fake.Shell("getprop ro.product.model", "SM-TEST\r\n");
    fake.Shell("getprop ro.build.fingerprint", "samsung/test/test:11/RP1A/1:user/release-keys\r\n");
    fake.Shell("getprop ro.product.cpu.abi", "x86_64\r\n");
    fake.Shell("wm size", "Physical size: 1600x900\r\n");
    fake.Shell("wm density", "Physical density: 240\r\n");
    fake.Shell("cat /proc/meminfo", "MemTotal:        3968340 kB\nMemFree: 1 kB\n");
    fake.Shell("cat /proc/cpuinfo",
               "processor\t: 0\nmodel name\t: Test CPU\nprocessor\t: 1\nmodel name\t: Test CPU\n");
}

}  // namespace

TEST(AdbClient, EmptyPathFailsWithoutRunning) {
    FakeAdb fake;
    AdbClient client("", fake.Runner());
    const auto r = client.Version();
    EXPECT_FALSE(r.Ok());
    EXPECT_FALSE(r.error.empty());
    EXPECT_TRUE(fake.calls.empty());
}

TEST(AdbClient, MissingAdbBinaryIsReported) {
    AdbClient client("C:\\definitely\\not\\here\\adb.exe");
    const auto r = client.Devices();
    EXPECT_FALSE(r.Ok());
    EXPECT_FALSE(r.error.empty());
}

TEST(AdbClient, DevicesParsesOutput) {
    FakeAdb fake;
    fake.Set("devices -l", Out("List of devices attached\r\n127.0.0.1:5555 device product:x model:y\r\n\r\n"));
    AdbClient client("adb.exe", fake.Runner());
    const auto r = client.Devices();
    ASSERT_TRUE(r.Ok());
    ASSERT_EQ(r.value->size(), 1u);
    EXPECT_EQ((*r.value)[0].serial, kSerial);
    EXPECT_TRUE((*r.value)[0].IsOnline());
}

TEST(AdbClient, DevicesReportsProcessFailure) {
    FakeAdb fake;
    fake.Set("devices -l", Failed(1, "adb server is out of date"));
    AdbClient client("adb.exe", fake.Runner());
    const auto r = client.Devices();
    EXPECT_FALSE(r.Ok());
    EXPECT_NE(r.error.find("out of date"), std::string::npos);
}

TEST(AdbClient, IsDeviceOnlineChecksState) {
    FakeAdb fake;
    fake.Set("devices -l", Out("List of devices attached\n127.0.0.1:5555 offline\n"));
    AdbClient client("adb.exe", fake.Runner());
    const auto r = client.IsDeviceOnline(kSerial);
    ASSERT_TRUE(r.Ok());
    EXPECT_FALSE(*r.value);
}

TEST(AdbClient, ConnectSuccessAndAlreadyConnected) {
    FakeAdb fake;
    fake.Set("connect 127.0.0.1:5555", Out("connected to 127.0.0.1:5555\n"));
    fake.Set("connect 127.0.0.1:5556", Out("already connected to 127.0.0.1:5556\n"));
    AdbClient client("adb.exe", fake.Runner());
    EXPECT_TRUE(client.Connect("127.0.0.1:5555").ok);
    EXPECT_TRUE(client.Connect("127.0.0.1:5556").ok);
}

TEST(AdbClient, ConnectFailureDetectedEvenWithExitCodeZero) {
    FakeAdb fake;
    fake.Set("connect 127.0.0.1:5555",
             Out("failed to connect to '127.0.0.1:5555': Connection refused\n"));
    AdbClient client("adb.exe", fake.Runner());
    const auto s = client.Connect("127.0.0.1:5555");
    EXPECT_FALSE(s.ok);
    EXPECT_NE(s.error.find("refused"), std::string::npos);
}

TEST(AdbClient, ConnectRejectsInvalidEndpointWithoutRunning) {
    FakeAdb fake;
    AdbClient client("adb.exe", fake.Runner());
    for (const char* bad : {"", "localhost", "-s:5555", "host:0", "host:70000", "a b:5555",
                            "127.0.0.1:5555 && calc"}) {
        EXPECT_FALSE(client.Connect(bad).ok) << bad;
    }
    EXPECT_TRUE(fake.calls.empty());
}

TEST(AdbClient, GetPropRejectsInvalidInputWithoutRunning) {
    FakeAdb fake;
    AdbClient client("adb.exe", fake.Runner());
    EXPECT_FALSE(client.GetProp("-s", "ro.build.version.sdk").Ok());
    EXPECT_FALSE(client.GetProp(kSerial, "ro.x; reboot").Ok());
    EXPECT_TRUE(fake.calls.empty());
}

TEST(AdbClient, DeviceInfoFullyPopulated) {
    FakeAdb fake;
    AddFullDevice(fake);
    AdbClient client("adb.exe", fake.Runner());
    const auto info = client.GetDeviceInfo(kSerial);
    EXPECT_TRUE(info.errors.empty());
    EXPECT_EQ(info.androidVersion, "11");
    EXPECT_EQ(info.apiLevel, 30);
    EXPECT_EQ(info.manufacturer, "samsung");
    EXPECT_EQ(info.model, "SM-TEST");
    EXPECT_EQ(info.cpuAbi, "x86_64");
    ASSERT_TRUE(info.screen.has_value());
    EXPECT_EQ(info.screen->width, 1600);
    EXPECT_EQ(info.screen->height, 900);
    EXPECT_EQ(info.densityDpi, 240);
    EXPECT_EQ(info.memTotalKb, 3968340u);
    EXPECT_EQ(info.cpuCores, 2);
    EXPECT_EQ(info.cpuModel, "Test CPU");
}

TEST(AdbClient, DeviceInfoKeepsUnavailableFieldsEmpty) {
    FakeAdb fake;
    AddFullDevice(fake);
    fake.Shell("wm size", "error: garbage\r\n");
    AdbClient client("adb.exe", fake.Runner());
    const auto info = client.GetDeviceInfo(kSerial);
    EXPECT_FALSE(info.screen.has_value());
    EXPECT_EQ(info.model, "SM-TEST");
    ASSERT_EQ(info.errors.size(), 1u);
    EXPECT_NE(info.errors[0].find("wm size"), std::string::npos);
}

TEST(AdbClient, DeviceInfoStopsWhenDeviceIsUnavailable) {
    FakeAdb fake;
    fake.Set(std::string("-s ") + kSerial + " shell getprop ro.build.version.release",
             Failed(1, "error: device offline"));
    AdbClient client("adb.exe", fake.Runner());
    const auto info = client.GetDeviceInfo(kSerial);
    EXPECT_FALSE(info.androidVersion.has_value());
    EXPECT_EQ(info.errors.size(), 1u);
    EXPECT_EQ(fake.calls.size(), 1u);
}

TEST(AdbClient, ListPackagesUsesThirdPartyFlag) {
    FakeAdb fake;
    fake.Shell("pm list packages -3", "package:com.example.game\r\n");
    AdbClient client("adb.exe", fake.Runner());
    const auto r = client.ListPackages(kSerial, true);
    ASSERT_TRUE(r.Ok());
    ASSERT_EQ(r.value->size(), 1u);
    EXPECT_EQ((*r.value)[0], "com.example.game");
}

TEST(AdbClient, LaunchAppSuccessAndFailure) {
    FakeAdb fake;
    const std::string prefix = "monkey -p ";
    const std::string suffix = " -c android.intent.category.LAUNCHER 1";
    fake.Shell(prefix + "com.example.game" + suffix,
               "  bash arg: -p\nEvents injected: 1\n## Network stats: elapsed time=10ms\n");
    fake.Shell(prefix + "com.example.missing" + suffix,
               "** No activities found to run, monkey aborted.\n");
    AdbClient client("adb.exe", fake.Runner());
    EXPECT_TRUE(client.LaunchApp(kSerial, "com.example.game").ok);
    EXPECT_FALSE(client.LaunchApp(kSerial, "com.example.missing").ok);
}

TEST(AdbClient, LaunchAppRejectsInvalidPackageWithoutRunning) {
    FakeAdb fake;
    AdbClient client("adb.exe", fake.Runner());
    EXPECT_FALSE(client.LaunchApp(kSerial, "com.app; reboot").ok);
    EXPECT_FALSE(client.LaunchApp(kSerial, "").ok);
    EXPECT_TRUE(fake.calls.empty());
}