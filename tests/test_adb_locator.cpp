#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>

#include "adb/AdbLocator.h"

using namespace adl::adb;
namespace fs = std::filesystem;

namespace {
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

void Touch(const fs::path& p) { std::ofstream(p).put('x'); }
}  // namespace

TEST(AdbLocator, ReportsNotFoundWhenNothingIsAvailable) {
    AdbLocatorOptions o;
    o.useRegistry = false;
    o.useEnvironment = false;
    o.configuredPath = "C:\\definitely\\missing\\adb.exe";
    o.bluestacksInstallDir = "C:\\definitely\\missing\\bs";
    o.androidSdkRoot = "C:\\definitely\\missing\\sdk";
    const auto r = LocateAdb(o);
    EXPECT_FALSE(r.Ok());
    EXPECT_EQ(r.attempts.size(), 3u);
}

TEST(AdbLocator, FindsHdAdbInBlueStacksDirectory) {
    TempDir dir("adl_test_bluestacks");
    Touch(dir.path / "HD-Adb.exe");
    AdbLocatorOptions o;
    o.useRegistry = false;
    o.useEnvironment = false;
    o.bluestacksInstallDir = dir.path;
    const auto r = LocateAdb(o);
    ASSERT_TRUE(r.Ok());
    EXPECT_EQ(r.found->source, "bluestacks");
}

TEST(AdbLocator, ConfiguredPathHasPriority) {
    TempDir dir("adl_test_configured");
    Touch(dir.path / "adb.exe");
    Touch(dir.path / "HD-Adb.exe");
    AdbLocatorOptions o;
    o.useRegistry = false;
    o.useEnvironment = false;
    o.configuredPath = dir.path / "adb.exe";
    o.bluestacksInstallDir = dir.path;
    const auto r = LocateAdb(o);
    ASSERT_TRUE(r.Ok());
    EXPECT_EQ(r.found->source, "config");
}

TEST(AdbLocator, FindsAdbInSdkPlatformTools) {
    TempDir dir("adl_test_sdk");
    fs::create_directories(dir.path / "platform-tools");
    Touch(dir.path / "platform-tools" / "adb.exe");
    AdbLocatorOptions o;
    o.useRegistry = false;
    o.useEnvironment = false;
    o.androidSdkRoot = dir.path;
    const auto r = LocateAdb(o);
    ASSERT_TRUE(r.Ok());
    EXPECT_EQ(r.found->source, "android-sdk");
}