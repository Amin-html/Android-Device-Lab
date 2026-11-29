#include <gtest/gtest.h>

#include <filesystem>
#include <string>
#include <vector>

#include "launcher/GameLauncher.h"

using namespace adl::launcher;
using adl::core::LaunchResult;
using adl::diagnostics::InstalledApp;
using adl::emulator::InstanceInfo;
namespace fs = std::filesystem;

namespace {

std::vector<InstalledApp> Catalog() {
    return {{"com.dts.freefiremax", "Free Fire MAX", "2.1", ""},
            {"com.android.settings", "Settings", "13", ""},
            {"com.supercell.brawlstars", "Brawl Stars", "60", ""}};
}

InstanceInfo Running() {
    InstanceInfo instance;
    instance.name = "Tiramisu64";
    instance.running = true;
    instance.vmState = "running";
    return instance;
}

adl::emulator::BluestacksInstall Install() {
    adl::emulator::BluestacksInstall install;
    install.installDir = "C:\\bs";
    install.playerExe = "C:\\bs\\HD-Player.exe";
    return install;
}

struct FakeStarter {
    std::vector<std::string> launches;
    bool ok = true;

    adl::emulator::DetachedStarter Starter() {
        return [this](const fs::path&, const std::vector<std::string>& args, const fs::path&) {
            std::string joined;
            for (const auto& a : args) {
                if (!joined.empty()) {
                    joined += ' ';
                }
                joined += a;
            }
            launches.push_back(joined);
            LaunchResult r;
            r.ok = ok;
            r.pid = ok ? 777u : 0u;
            if (!ok) {
                r.error = "access denied";
            }
            return r;
        };
    }
};

}  // namespace

TEST(Launcher, SearchIsCaseInsensitiveOnLabelAndPackage) {
    const auto byLabel = SearchApps(Catalog(), "free FIRE");
    ASSERT_EQ(byLabel.size(), 1u);
    EXPECT_EQ(byLabel[0].package, "com.dts.freefiremax");

    const auto byPackage = SearchApps(Catalog(), "SUPERCELL");
    ASSERT_EQ(byPackage.size(), 1u);
    EXPECT_EQ(byPackage[0].label, "Brawl Stars");

    EXPECT_TRUE(SearchApps(Catalog(), "nothing-like-this").empty());
}

TEST(Launcher, EmptyQueryReturnsEverything) {
    EXPECT_EQ(SearchApps(Catalog(), "").size(), 3u);
    EXPECT_EQ(SearchApps(Catalog(), "   ").size(), 3u);
}

TEST(Launcher, FindsBothFreeFireEditions) {
    auto apps = Catalog();
    apps.push_back({"com.dts.freefireth", "Free Fire", "1.0", ""});
    const auto found = FindFreeFire(apps);
    ASSERT_EQ(found.size(), 2u);
    EXPECT_EQ(found[0].package, "com.dts.freefiremax");
    EXPECT_EQ(found[1].package, "com.dts.freefireth");
    EXPECT_TRUE(FindFreeFire({{"com.android.settings", "Settings", "13", ""}}).empty());
}

TEST(Launcher, LaunchSendsBlueStacksCommand) {
    FakeStarter fake;
    GameLauncher launcher(Install(), fake.Starter());
    const auto status = launcher.Launch(Running(), "com.dts.freefiremax", Catalog());
    ASSERT_TRUE(status.ok) << status.message;
    EXPECT_EQ(status.pid, 777u);
    ASSERT_EQ(fake.launches.size(), 1u);
    EXPECT_EQ(fake.launches[0],
              "--instance Tiramisu64 --cmd launchAppWithBsx --package com.dts.freefiremax");
}

TEST(Launcher, LaunchRequiresRunningInstance) {
    FakeStarter fake;
    GameLauncher launcher(Install(), fake.Starter());
    auto instance = Running();
    instance.running = false;
    EXPECT_FALSE(launcher.Launch(instance, "com.dts.freefiremax", Catalog()).ok);
    EXPECT_TRUE(fake.launches.empty());
}

TEST(Launcher, LaunchRequiresKnownPackage) {
    FakeStarter fake;
    GameLauncher launcher(Install(), fake.Starter());
    const auto status = launcher.Launch(Running(), "com.example.missing", Catalog());
    EXPECT_FALSE(status.ok);
    EXPECT_TRUE(fake.launches.empty());
}

TEST(Launcher, LaunchRejectsInvalidNames) {
    FakeStarter fake;
    GameLauncher launcher(Install(), fake.Starter());
    EXPECT_FALSE(launcher.Launch(Running(), "com.app; calc", Catalog()).ok);
    EXPECT_FALSE(launcher.Launch(Running(), "", Catalog()).ok);
    auto instance = Running();
    instance.name = "a;calc";
    EXPECT_FALSE(launcher.Launch(instance, "com.dts.freefiremax", Catalog()).ok);
    EXPECT_TRUE(fake.launches.empty());
}

TEST(Launcher, LaunchReportsStarterFailure) {
    FakeStarter fake;
    fake.ok = false;
    GameLauncher launcher(Install(), fake.Starter());
    const auto status = launcher.Launch(Running(), "com.dts.freefiremax", Catalog());
    EXPECT_FALSE(status.ok);
    EXPECT_NE(status.message.find("access denied"), std::string::npos);
}