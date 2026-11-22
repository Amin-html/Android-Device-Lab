#include <gtest/gtest.h>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <filesystem>
#include <string>

#include "core/ProcessLauncher.h"

using namespace adl::core;

TEST(ProcessLauncher, FindsCurrentProcessByName) {
    wchar_t buffer[MAX_PATH];
    const DWORD n = GetModuleFileNameW(nullptr, buffer, MAX_PATH);
    ASSERT_NE(n, 0u);
    const auto name = std::filesystem::path(std::wstring(buffer, n)).filename().wstring();
    const auto pids = FindProcessIds(name);
    EXPECT_NE(std::find(pids.begin(), pids.end(), GetCurrentProcessId()), pids.end());
}

TEST(ProcessLauncher, UnknownProcessNameReturnsEmpty) {
    EXPECT_TRUE(FindProcessIds(L"definitely-not-running-1234.exe").empty());
}

TEST(ProcessLauncher, StartsDetachedProcess) {
    wchar_t dir[MAX_PATH];
    const UINT n = GetSystemDirectoryW(dir, MAX_PATH);
    const auto cmd = std::filesystem::path(std::wstring(dir, n)) / L"cmd.exe";
    const auto r = StartDetached(cmd, {"/c", "exit", "0"});
    EXPECT_TRUE(r.ok) << r.error;
    EXPECT_NE(r.pid, 0u);
}

TEST(ProcessLauncher, FailsForMissingExecutable) {
    const auto r = StartDetached("C:\\definitely\\not\\here.exe", {});
    EXPECT_FALSE(r.ok);
    EXPECT_FALSE(r.error.empty());
}

TEST(ProcessLauncher, RejectsEmptyPathAndNulArgument) {
    EXPECT_FALSE(StartDetached("", {}).ok);
    EXPECT_FALSE(StartDetached("C:\\Windows\\System32\\cmd.exe", {std::string("a\0b", 3)}).ok);
}