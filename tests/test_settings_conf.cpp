#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <string>

#include "settings/BluestacksConf.h"

using adl::settings::BluestacksConf;
namespace fs = std::filesystem;

namespace {
const char* kConf =
    "# comment\r\n"
    "bst.system_ram=\"32598\"\r\n"
    "bst.instance.Tiramisu64.cpus=\"8\"\r\n"
    "bst.instance.Tiramisu64.dpi=\"240\"\r\n"
    "bst.instance.Tiramisu64.display_name=\"BlueStacks App Player\"\r\n"
    "bst.instance.Tiramisu64.bad_number=\"12abc\"\r\n"
    "bst.unquoted=value\r\n"
    "\r\n"
    "garbage line without equals\r\n";
}  // namespace

TEST(BluestacksConf, ParsesKeyValuePairs) {
    const auto conf = BluestacksConf::Parse(kConf);
    EXPECT_EQ(conf.Get("bst.system_ram"), "32598");
    EXPECT_EQ(conf.Get("bst.unquoted"), "value");
    EXPECT_FALSE(conf.Get("missing").has_value());
    EXPECT_FALSE(conf.Get("garbage line without equals").has_value());
    EXPECT_FALSE(conf.Get("# comment").has_value());
}

TEST(BluestacksConf, InstanceHelpers) {
    const auto conf = BluestacksConf::Parse(kConf);
    EXPECT_EQ(conf.GetInstance("Tiramisu64", "dpi"), "240");
    EXPECT_EQ(conf.GetInstanceInt("Tiramisu64", "cpus"), 8);
    EXPECT_FALSE(conf.GetInstanceInt("Tiramisu64", "display_name").has_value());
    EXPECT_FALSE(conf.GetInstanceInt("Tiramisu64", "bad_number").has_value());
    EXPECT_FALSE(conf.GetInstance("Other", "dpi").has_value());
}

TEST(BluestacksConf, LoadReportsMissingFile) {
    std::string error;
    const auto conf = BluestacksConf::Load("C:\\definitely\\not\\here\\bluestacks.conf", &error);
    EXPECT_FALSE(conf.has_value());
    EXPECT_FALSE(error.empty());
}

TEST(BluestacksConf, LoadReadsFile) {
    const fs::path path = fs::temp_directory_path() / "adl_test_bluestacks.conf";
    {
        std::ofstream out(path, std::ios::binary);
        out << kConf;
    }
    std::string error;
    const auto conf = BluestacksConf::Load(path, &error);
    std::error_code ec;
    fs::remove(path, ec);
    ASSERT_TRUE(conf.has_value()) << error;
    EXPECT_EQ(conf->GetInstance("Tiramisu64", "cpus"), "8");
}