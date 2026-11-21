#include <gtest/gtest.h>

#include "adb/AdbParsers.h"
#include "adb/Validation.h"

using namespace adl::adb;

TEST(Validation, Serial) {
    EXPECT_TRUE(IsValidSerial("127.0.0.1:5555"));
    EXPECT_TRUE(IsValidSerial("emulator-5554"));
    EXPECT_FALSE(IsValidSerial(""));
    EXPECT_FALSE(IsValidSerial("-s"));
    EXPECT_FALSE(IsValidSerial("a b"));
    EXPECT_FALSE(IsValidSerial("a;b"));
    EXPECT_FALSE(IsValidSerial("a&&calc"));
}

TEST(Validation, PackageName) {
    EXPECT_TRUE(IsValidPackageName("com.dts.freefireth"));
    EXPECT_TRUE(IsValidPackageName("org.example.app_1"));
    EXPECT_FALSE(IsValidPackageName("singlesegment"));
    EXPECT_FALSE(IsValidPackageName("com..app"));
    EXPECT_FALSE(IsValidPackageName("com.app."));
    EXPECT_FALSE(IsValidPackageName("com.1app"));
    EXPECT_FALSE(IsValidPackageName("com.app; rm -rf /"));
    EXPECT_FALSE(IsValidPackageName(""));
}

TEST(AdbParsers, Devices) {
    const std::string out =
        "List of devices attached\r\n"
        "* daemon not running. starting it now on port 5037 *\r\n"
        "emulator-5554          device product:SM_G988N model:SM_G988N device:beyond transport_id:1\r\n"
        "127.0.0.1:5555         offline\r\n"
        "\r\n";
    const auto devices = ParseDevices(out);
    ASSERT_EQ(devices.size(), 2u);
    EXPECT_EQ(devices[0].serial, "emulator-5554");
    EXPECT_TRUE(devices[0].IsOnline());
    EXPECT_EQ(devices[0].attributes.at("model"), "SM_G988N");
    EXPECT_EQ(devices[1].serial, "127.0.0.1:5555");
    EXPECT_EQ(devices[1].state, "offline");
    EXPECT_FALSE(devices[1].IsOnline());
}

TEST(AdbParsers, DevicesEmpty) {
    EXPECT_TRUE(ParseDevices("List of devices attached\n\n").empty());
    EXPECT_TRUE(ParseDevices("").empty());
}

TEST(AdbParsers, WmSize) {
    const auto plain = ParseWmSize("Physical size: 1080x1920\n");
    ASSERT_TRUE(plain.has_value());
    EXPECT_EQ(plain->width, 1080);
    EXPECT_EQ(plain->height, 1920);

    const auto overridden = ParseWmSize("Physical size: 1080x1920\nOverride size: 720x1280\n");
    ASSERT_TRUE(overridden.has_value());
    EXPECT_EQ(overridden->width, 720);

    EXPECT_FALSE(ParseWmSize("error: closed").has_value());
    EXPECT_FALSE(ParseWmSize("Physical size: axb").has_value());
}

TEST(AdbParsers, WmDensity) {
    EXPECT_EQ(ParseWmDensity("Physical density: 240\n"), 240);
    EXPECT_EQ(ParseWmDensity("Physical density: 240\nOverride density: 320\n"), 320);
    EXPECT_FALSE(ParseWmDensity("nothing here").has_value());
}

TEST(AdbParsers, MemTotal) {
    const auto kb = ParseMemTotalKb("MemTotal:        3968340 kB\nMemFree:  1000 kB\n");
    ASSERT_TRUE(kb.has_value());
    EXPECT_EQ(*kb, 3968340u);
    EXPECT_FALSE(ParseMemTotalKb("MemFree: 1 kB").has_value());
}

TEST(AdbParsers, PackageList) {
    const auto pkgs = ParsePackageList(
        "package:com.dts.freefireth\r\npackage:com.android.settings\r\n"
        "package:bad name\r\njunk line\r\n");
    ASSERT_EQ(pkgs.size(), 2u);
    EXPECT_EQ(pkgs[0], "com.dts.freefireth");
    EXPECT_EQ(pkgs[1], "com.android.settings");
}