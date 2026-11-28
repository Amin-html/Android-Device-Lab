#include <gtest/gtest.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

#include "settings/BluestacksConf.h"
#include "settings/ConfigBackup.h"
#include "settings/EmulatorSettings.h"

using namespace adl::settings;
namespace fs = std::filesystem;

namespace {

const char* kConf =
    "bst.instance.Tiramisu64.cpus=\"8\"\r\n"
    "bst.instance.Tiramisu64.ram=\"24448\"\r\n"
    "bst.instance.Tiramisu64.dpi=\"240\"\r\n"
    "bst.instance.Tiramisu64.fb_width=\"1600\"\r\n"
    "bst.instance.Tiramisu64.fb_height=\"900\"\r\n"
    "bst.instance.Tiramisu64.max_fps=\"240\"\r\n"
    "bst.instance.Tiramisu64.enable_high_fps=\"1\"\r\n";

EmulatorSettings Current() {
    return ReadSettings(BluestacksConf::Parse(kConf), "Tiramisu64");
}

HostLimits Host() {
    HostLimits host;
    host.logicalCpus = 16;
    host.ramMb = 32598;
    return host;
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

void Write(const fs::path& p, const std::string& text) {
    std::ofstream out(p, std::ios::binary);
    out << text;
}

std::string Read(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

}  // namespace

TEST(EmulatorSettings, ReadsSettingsFromConf) {
    const auto s = Current();
    EXPECT_EQ(s.width, 1600);
    EXPECT_EQ(s.height, 900);
    EXPECT_EQ(s.dpi, 240);
    EXPECT_EQ(s.cpus, 8);
    EXPECT_EQ(s.ramMb, 24448);
    EXPECT_EQ(s.maxFps, 240);
    ASSERT_TRUE(s.highFps.has_value());
    EXPECT_TRUE(*s.highFps);
}

TEST(EmulatorSettings, PlanSkipsUnchangedValues) {
    const auto plan = PlanChanges(Current(), Current(), Host());
    EXPECT_TRUE(plan.changes.empty());
    EXPECT_TRUE(plan.Ok());
    EXPECT_FALSE(plan.RequiresRestart());
}

TEST(EmulatorSettings, PlanKeepsOldValueAndMarksRestart) {
    EmulatorSettings requested;
    requested.dpi = 320;
    const auto plan = PlanChanges(Current(), requested, Host());
    ASSERT_EQ(plan.changes.size(), 1u);
    EXPECT_EQ(plan.changes[0].key, "dpi");
    EXPECT_EQ(plan.changes[0].currentValue, "240");
    EXPECT_EQ(plan.changes[0].newValue, "320");
    EXPECT_TRUE(plan.RequiresRestart());
    EXPECT_TRUE(plan.Ok());
}

TEST(EmulatorSettings, PlanRejectsOutOfRangeValues) {
    EmulatorSettings requested;
    requested.dpi = 5000;
    requested.cpus = 99;
    requested.ramMb = 64000;
    requested.maxFps = 0;
    const auto plan = PlanChanges(Current(), requested, Host());
    EXPECT_FALSE(plan.Ok());
    EXPECT_TRUE(plan.changes.empty());
    ASSERT_EQ(plan.issues.size(), 4u);
    for (const auto& issue : plan.issues) {
        EXPECT_TRUE(issue.blocking) << issue.field;
    }
}

TEST(EmulatorSettings, WidthAndHeightMustBeSetTogether) {
    EmulatorSettings requested;
    requested.width = 1280;
    const auto plan = PlanChanges(Current(), requested, Host());
    EXPECT_FALSE(plan.Ok());
    ASSERT_EQ(plan.issues.size(), 1u);
    EXPECT_EQ(plan.issues[0].field, "resolution");
    EXPECT_TRUE(plan.changes.empty());
}

TEST(EmulatorSettings, WarnsWhenUsingAllCpusOrMostMemory) {
    EmulatorSettings requested;
    requested.cpus = 16;
    requested.ramMb = 30000;
    const auto plan = PlanChanges(Current(), requested, Host());
    EXPECT_TRUE(plan.Ok());
    EXPECT_EQ(plan.changes.size(), 2u);
    ASSERT_EQ(plan.issues.size(), 2u);
    for (const auto& issue : plan.issues) {
        EXPECT_FALSE(issue.blocking) << issue.field;
    }
}

TEST(EmulatorSettings, UnknownHostSkipsHostChecks) {
    EmulatorSettings requested;
    requested.cpus = 32;
    requested.ramMb = 64000;
    const auto plan = PlanChanges(Current(), requested, HostLimits{});
    EXPECT_TRUE(plan.Ok());
    EXPECT_EQ(plan.changes.size(), 2u);
    EXPECT_TRUE(plan.issues.empty());
}

TEST(ConfigBackup, CopiesFilesAndVerifiesContent) {
    TempDir dir("adl_test_backup_ok");
    const auto a = dir.path / "bluestacks.conf";
    const auto b = dir.path / "Tiramisu64.bstk";
    Write(a, "alpha");
    Write(b, "beta\r\nbeta");
    const auto result = BackupFiles({a, b}, dir.path / "backups", "20261128-120000");
    ASSERT_TRUE(result.Ok()) << result.error;
    ASSERT_EQ(result.files.size(), 2u);
    EXPECT_EQ(result.files[0].filename().string(), "bluestacks.conf.20261128-120000.bak");
    EXPECT_EQ(Read(result.files[0]), "alpha");
    EXPECT_EQ(Read(result.files[1]), "beta\r\nbeta");
    EXPECT_EQ(MakeTimestamp().size(), 15u);
}

TEST(ConfigBackup, FailsBeforeCreatingAnythingWhenSourceIsMissing) {
    TempDir dir("adl_test_backup_missing");
    const auto a = dir.path / "bluestacks.conf";
    Write(a, "alpha");
    const auto result = BackupFiles({a, dir.path / "missing.cfg"}, dir.path / "backups", "20261128-120000");
    EXPECT_FALSE(result.Ok());
    EXPECT_FALSE(result.error.empty());
    EXPECT_FALSE(fs::exists(dir.path / "backups"));
}

TEST(ConfigBackup, DoesNotOverwriteExistingBackups) {
    TempDir dir("adl_test_backup_twice");
    const auto a = dir.path / "bluestacks.conf";
    Write(a, "one");
    const auto first = BackupFiles({a}, dir.path / "backups", "20261128-120000");
    Write(a, "two");
    const auto second = BackupFiles({a}, dir.path / "backups", "20261128-120000");
    ASSERT_TRUE(first.Ok());
    ASSERT_TRUE(second.Ok());
    EXPECT_NE(first.files[0], second.files[0]);
    EXPECT_EQ(Read(first.files[0]), "one");
    EXPECT_EQ(Read(second.files[0]), "two");
}