#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>

#include "core/AppConfig.h"

namespace fs = std::filesystem;
using adl::core::AppConfig;

namespace {
fs::path TempFile(const char* name) {
    const auto dir = fs::temp_directory_path() / "adl_config_test";
    fs::create_directories(dir);
    fs::remove(dir / name);
    return dir / name;
}
}  // namespace

TEST(AppConfig, MissingFileGivesDefaults) {
    const auto r = adl::core::LoadAppConfig(TempFile("none.json"));
    EXPECT_TRUE(r.error.empty());
    EXPECT_EQ(r.config.refreshIntervalMs, 2000);
}

TEST(AppConfig, RoundTripAndOverwrite) {
    const auto path = TempFile("round.json");
    AppConfig c;
    c.adbPath = "C:\\platform-tools\\adb.exe";
    EXPECT_EQ(adl::core::SaveAppConfig(c, path), "");
    c.instance = "Pie64";
    EXPECT_EQ(adl::core::SaveAppConfig(c, path), "");
    const auto r = adl::core::LoadAppConfig(path);
    EXPECT_EQ(r.config.adbPath, c.adbPath);
    EXPECT_EQ(r.config.instance, "Pie64");
}

TEST(AppConfig, DamagedOrWrongTypesAreReported) {
    const auto path = TempFile("bad.json");
    std::ofstream(path) << "{broken";
    EXPECT_FALSE(adl::core::LoadAppConfig(path).error.empty());
    std::ofstream(path, std::ios::trunc) << R"({"adbPath": 5})";
    EXPECT_FALSE(adl::core::LoadAppConfig(path).error.empty());
}
