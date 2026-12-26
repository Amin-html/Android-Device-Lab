#include <gtest/gtest.h>

#include <filesystem>
#include <map>
#include <string>
#include <vector>

#include "settings/AndroidDisplay.h"

namespace fs = std::filesystem;
using namespace adl;

namespace {

// Ключ: команда shell через пробел. Всё, чего нет в таблице, отвечает пустым выводом.
struct Fake {
    std::map<std::string, std::string> out;
    std::vector<std::string> calls;
    unsigned long pidofExit = 0;
    std::string stderrText;

    adb::AdbClient Client() {
        return adb::AdbClient("adb", [this](const fs::path&, const std::vector<std::string>& args,
                                            const core::ProcessOptions&) {
            std::string cmd;
            for (std::size_t i = 3; i < args.size(); ++i) {
                cmd += (cmd.empty() ? "" : " ") + args[i];
            }
            calls.push_back(cmd);
            core::ProcessResult r;
            r.stdoutText = out[cmd];
            r.stderrText = stderrText;
            if (cmd.rfind("pidof", 0) == 0) {
                r.exitCode = pidofExit;
            }
            return r;
        });
    }
    void Readable() {
        out["wm size"] = "Physical size: 1600x900\n";
        out["wm density"] = "Physical density: 240\nOverride density: 320\n";
        out["settings get system accelerometer_rotation"] = "1\n";
        out["settings get system user_rotation"] = "0\n";
    }
    bool Called(const std::string& c) const {
        for (const auto& x : calls) {
            if (x == c) {
                return true;
            }
        }
        return false;
    }
};

fs::path BackupDir() {
    const auto dir = fs::temp_directory_path() / "adl_display_test";
    fs::remove_all(dir);
    return dir;
}

}  // namespace

TEST(AndroidDisplay, ApplyBacksUpThenRestores) {
    Fake fake;
    fake.Readable();
    const auto client = fake.Client();
    settings::DisplayRequest request;
    request.size = adb::ScreenSize{1280, 720};
    request.rotation = 1;
    const auto applied = settings::ApplyDisplay(client, "127.0.0.1:5555", request, BackupDir(), "t");
    ASSERT_TRUE(applied.ok) << applied.error;
    EXPECT_TRUE(fs::exists(applied.backupFile));
    EXPECT_TRUE(fake.Called("wm size 1280x720"));
    EXPECT_TRUE(fake.Called("settings put system user_rotation 1"));

    fake.calls.clear();
    const auto restored = settings::RestoreDisplay(client, "127.0.0.1:5555", applied.backupFile);
    ASSERT_TRUE(restored.ok) << restored.error;
    EXPECT_TRUE(fake.Called("wm size reset"));
    EXPECT_TRUE(fake.Called("wm density 320"));
    EXPECT_TRUE(fake.Called("settings put system accelerometer_rotation 1"));
    EXPECT_FALSE(settings::RestoreDisplay(client, "emulator-5554", applied.backupFile).ok);
}

TEST(AndroidDisplay, NothingChangesWhenStateIsUnreadable) {
    Fake fake;  // wm отвечает пустым выводом
    const auto client = fake.Client();
    settings::DisplayRequest request;
    request.dpi = 320;
    EXPECT_FALSE(settings::ApplyDisplay(client, "emulator-5554", request, BackupDir(), "t").ok);
    EXPECT_FALSE(fake.Called("wm density 320"));
}

TEST(AndroidDisplay, InvalidRequestRunsNothing) {
    Fake fake;
    const auto client = fake.Client();
    settings::DisplayRequest request;
    request.dpi = 5000;
    EXPECT_FALSE(settings::ApplyDisplay(client, "emulator-5554", request, BackupDir(), "t").ok);
    EXPECT_TRUE(fake.calls.empty());
}

TEST(AppState, PidofResultsAndClosedShell) {
    Fake fake;
    const auto client = fake.Client();
    fake.out["pidof com.example.app"] = "1234\n";
    EXPECT_EQ(client.IsAppRunning("emulator-5554", "com.example.app").value, true);
    fake.out["pidof com.example.app"] = "";
    fake.pidofExit = 1;
    EXPECT_EQ(client.IsAppRunning("emulator-5554", "com.example.app").value, false);
    fake.stderrText = "error: closed";
    EXPECT_FALSE(client.IsAppRunning("emulator-5554", "com.example.app").Ok());
}
