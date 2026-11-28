#include <gtest/gtest.h>

#include <algorithm>
#include <filesystem>
#include <map>
#include <string>
#include <vector>

#include "adb/AdbClient.h"
#include "diagnostics/AppCache.h"
#include "diagnostics/Diagnostics.h"
#include "settings/BluestacksConf.h"

using namespace adl::diagnostics;
using adl::adb::AdbDevice;
using adl::emulator::InstanceInfo;
using adl::settings::BluestacksConf;
namespace fs = std::filesystem;

namespace {

const char* kConf =
    "bst.system_ram=\"32598\"\r\n"
    "bst.prefer_dedicated_gpu=\"1\"\r\n"
    "bst.instance.Tiramisu64.cpus=\"8\"\r\n"
    "bst.instance.Tiramisu64.ram=\"24448\"\r\n"
    "bst.instance.Tiramisu64.dpi=\"240\"\r\n"
    "bst.instance.Tiramisu64.fb_width=\"1600\"\r\n"
    "bst.instance.Tiramisu64.fb_height=\"900\"\r\n"
    "bst.instance.Tiramisu64.max_fps=\"240\"\r\n"
    "bst.instance.Tiramisu64.enable_high_fps=\"1\"\r\n"
    "bst.instance.Tiramisu64.graphics_engine=\"aga\"\r\n"
    "bst.instance.Tiramisu64.graphics_renderer=\"vlcn\"\r\n"
    "bst.instance.Tiramisu64.vulkan_supported=\"1\"\r\n"
    "bst.instance.Tiramisu64.adb_port=\"5555\"\r\n";

DiagnosticsInputs FullInputs() {
    DiagnosticsInputs in;
    in.instanceName = "Tiramisu64";

    InstanceInfo instance;
    instance.name = "Tiramisu64";
    instance.running = true;
    instance.vmState = "running";
    instance.memoryMb = 24448;
    instance.cpus = 8;
    instance.adbHostPort = 5555;
    instance.adbEndpoint = "127.0.0.1:5555";
    in.instance = instance;

    in.adbSerial = "emulator-5554";
    in.deviceProps = {{"ro.build.version.release", "13"},
                      {"ro.build.version.sdk", "33"},
                      {"ro.product.manufacturer", "samsung"},
                      {"ro.product.model", "SM-TEST"},
                      {"ro.build.fingerprint", "samsung/test:13"},
                      {"ro.product.cpu.abi", "x86_64"},
                      {"ro.product.cpu.abilist", "x86_64,x86"},
                      {"ro.sf.lcd_density", "240"},
                      {"ro.opengles.version", "196608"},
                      {"ro.hardware.egl", "emulation"}};
    in.conf = BluestacksConf::Parse(kConf);
    in.apps = std::vector<InstalledApp>{{"com.dts.freefiremax", "Free Fire MAX", "2.1", ""},
                                        {"com.android.settings", "Settings", "13", ""}};
    return in;
}

std::optional<std::string> ValueOf(const DiagnosticsReport& report, const char* name) {
    const auto* item = report.Find(name);
    if (!item) {
        return std::nullopt;
    }
    return item->value;
}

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

struct FakeAdb {
    std::map<std::string, std::string> props;
    std::vector<std::string> calls;
    bool fail = false;

    adl::adb::CommandRunner Runner() {
        return [this](const fs::path&, const std::vector<std::string>& args,
                      const adl::core::ProcessOptions&) {
            calls.push_back(Join(args));
            adl::core::ProcessResult r;
            if (fail) {
                r.exitCode = 1;
                r.stderrText = "error: device offline";
                r.message = "process exited with code 1";
                return r;
            }
            if (args.size() == 5 && args[2] == "shell" && args[3] == "getprop") {
                const auto it = props.find(args[4]);
                if (it != props.end()) {
                    r.stdoutText = it->second + "\r\n";
                }
            }
            return r;
        };
    }
};

}  // namespace

TEST(AppCache, ParsesAppsAndSkipsInvalidEntries) {
    const auto r = ParseAppCache(R"([
      {"package":"com.dts.freefiremax","appLabel":"Free Fire MAX","versionName":"2.1","activity":"com.dts.freefiremax.MainActivity","installDate":"x"},
      {"package":"com.android.settings","appLabel":"Settings"},
      {"appLabel":"No package"},
      {"package":"bad name","appLabel":"x"},
      "not an object"
    ])");
    ASSERT_TRUE(r.Ok());
    ASSERT_EQ(r.apps->size(), 2u);
    EXPECT_EQ((*r.apps)[0].package, "com.dts.freefiremax");
    EXPECT_EQ((*r.apps)[0].label, "Free Fire MAX");
    EXPECT_EQ((*r.apps)[1].versionName, "");
}

TEST(AppCache, RejectsBadInput) {
    EXPECT_FALSE(ParseAppCache("{}").Ok());
    EXPECT_FALSE(ParseAppCache("not json").Ok());
    EXPECT_FALSE(ParseAppCache("").Ok());
    EXPECT_FALSE(ParseAppCache("{}").error.empty());
}

TEST(AppCache, EmptyArrayIsValid) {
    const auto r = ParseAppCache("[]");
    ASSERT_TRUE(r.Ok());
    EXPECT_TRUE(r.apps->empty());
    EXPECT_TRUE(ParseAppCache("\xEF\xBB\xBF[]").Ok());
}

TEST(Diagnostics, FullReportUsesRealSources) {
    const auto report = BuildDiagnostics(FullInputs());
    EXPECT_EQ(ValueOf(report, "Android Version"), "13");
    EXPECT_EQ(ValueOf(report, "API Level"), "33");
    EXPECT_EQ(ValueOf(report, "Device Model"), "SM-TEST");
    EXPECT_EQ(ValueOf(report, "CPU Architecture"), "x86_64");
    EXPECT_EQ(ValueOf(report, "OpenGL ES Version"), "3.0");
    EXPECT_EQ(ValueOf(report, "Screen Resolution"), "1600x900");
    EXPECT_EQ(ValueOf(report, "Density DPI"), "240");
    EXPECT_EQ(ValueOf(report, "RAM"), "24448 MB");
    EXPECT_EQ(ValueOf(report, "CPU Cores"), "8");
    EXPECT_EQ(ValueOf(report, "Installed Packages"), "2");
    EXPECT_EQ(ValueOf(report, "Max FPS"), "240");

    const auto connection = ValueOf(report, "Emulator Connection Status");
    ASSERT_TRUE(connection.has_value());
    EXPECT_NE(connection->find("ADB online"), std::string::npos);

    const auto* gpu = report.Find("GPU information");
    ASSERT_NE(gpu, nullptr);
    EXPECT_FALSE(gpu->value.has_value());
    EXPECT_FALSE(gpu->note.empty());

    const auto* model = report.Find("Device Model");
    ASSERT_NE(model, nullptr);
    EXPECT_NE(model->note.find("Emulated"), std::string::npos);
    EXPECT_TRUE(report.warnings.empty());
}

TEST(Diagnostics, MissingSourcesAreUnavailableNotInvented) {
    DiagnosticsInputs in;
    in.instanceName = "X";
    const auto report = BuildDiagnostics(in);
    EXPECT_FALSE(report.items.empty());
    for (const auto& item : report.items) {
        EXPECT_FALSE(item.value.has_value()) << item.name;
    }
    EXPECT_FALSE(report.warnings.empty());
}

TEST(Diagnostics, DpiMismatchProducesWarning) {
    auto in = FullInputs();
    in.deviceProps["ro.sf.lcd_density"] = "320";
    const auto report = BuildDiagnostics(in);
    EXPECT_EQ(ValueOf(report, "Density DPI"), "320");
    const bool warned = std::any_of(report.warnings.begin(), report.warnings.end(), [](const std::string& w) {
        return w.find("DPI") != std::string::npos;
    });
    EXPECT_TRUE(warned);
}

TEST(Diagnostics, GlesVersionFormatting) {
    EXPECT_EQ(FormatGlesVersion("196608"), "3.0");
    EXPECT_EQ(FormatGlesVersion("196609"), "3.1");
    EXPECT_EQ(FormatGlesVersion("131072"), "2.0");
    EXPECT_EQ(FormatGlesVersion("abc"), "abc");
    EXPECT_EQ(FormatGlesVersion(""), "");
}

TEST(Diagnostics, PickDeviceSerial) {
    AdbDevice a;
    a.serial = "emulator-5554";
    a.state = "device";
    AdbDevice b;
    b.serial = "emulator-5556";
    b.state = "device";
    AdbDevice offline;
    offline.serial = "127.0.0.1:5555";
    offline.state = "offline";

    EXPECT_EQ(PickDeviceSerial({a, b}, 5555), "emulator-5554");
    EXPECT_EQ(PickDeviceSerial({a, b}, 5559), "");
    EXPECT_EQ(PickDeviceSerial({a}, std::nullopt), "emulator-5554");
    EXPECT_EQ(PickDeviceSerial({a, b}, std::nullopt), "");
    EXPECT_EQ(PickDeviceSerial({offline}, 5555), "");
}

TEST(Diagnostics, CollectReadsOnlyGetprop) {
    FakeAdb fake;
    fake.props = {{"ro.build.version.release", "13"}, {"ro.sf.lcd_density", "240"}};
    const adl::adb::AdbClient client("adb.exe", fake.Runner());
    DiagnosticsInputs in;
    CollectDeviceProps(client, "emulator-5554", in);
    EXPECT_EQ(in.adbSerial, "emulator-5554");
    EXPECT_TRUE(in.adbError.empty());
    EXPECT_EQ(in.deviceProps.size(), 2u);
    EXPECT_EQ(fake.calls.size(), DeviceDiagnosticProps().size());
    for (const auto& call : fake.calls) {
        EXPECT_NE(call.find(" shell getprop "), std::string::npos) << call;
    }
}

TEST(Diagnostics, CollectStopsWhenDeviceIsUnreachable) {
    FakeAdb fake;
    fake.fail = true;
    const adl::adb::AdbClient client("adb.exe", fake.Runner());
    DiagnosticsInputs in;
    CollectDeviceProps(client, "emulator-5554", in);
    EXPECT_FALSE(in.adbError.empty());
    EXPECT_TRUE(in.deviceProps.empty());
    EXPECT_EQ(fake.calls.size(), 1u);
}