#include <gtest/gtest.h>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <chrono>
#include <filesystem>
#include <string>

#include "core/ProcessRunner.h"

using adl::core::ProcessError;
using adl::core::ProcessOptions;
using adl::core::RunProcess;

namespace {
std::filesystem::path System32(const wchar_t* exe) {
    wchar_t buf[MAX_PATH];
    const UINT n = GetSystemDirectoryW(buf, MAX_PATH);
    return std::filesystem::path(std::wstring(buf, n)) / exe;
}
}  // namespace

TEST(ProcessRunner, CapturesStdout) {
    const auto r = RunProcess(System32(L"cmd.exe"), {"/c", "echo", "hello"});
    EXPECT_TRUE(r.Ok());
    EXPECT_NE(r.stdoutText.find("hello"), std::string::npos);
}

TEST(ProcessRunner, ReportsNonZeroExitCode) {
    const auto r = RunProcess(System32(L"cmd.exe"), {"/c", "exit", "3"});
    EXPECT_EQ(r.error, ProcessError::None);
    EXPECT_EQ(r.exitCode, 3u);
    EXPECT_FALSE(r.Ok());
}

TEST(ProcessRunner, TerminatesOnTimeout) {
    ProcessOptions opt;
    opt.timeout = std::chrono::milliseconds(500);
    const auto start = std::chrono::steady_clock::now();
    const auto r = RunProcess(System32(L"ping.exe"), {"-n", "6", "127.0.0.1"}, opt);
    const auto elapsed = std::chrono::steady_clock::now() - start;
    EXPECT_EQ(r.error, ProcessError::Timeout);
    EXPECT_LT(elapsed, std::chrono::seconds(3));
}

TEST(ProcessRunner, FailsForMissingExecutable) {
    const auto r = RunProcess("C:\\definitely\\not\\here.exe", {});
    EXPECT_EQ(r.error, ProcessError::StartFailed);
    EXPECT_FALSE(r.message.empty());
}

TEST(ProcessRunner, RejectsEmptyExecutable) {
    EXPECT_EQ(RunProcess("", {}).error, ProcessError::InvalidArgument);
}

TEST(ProcessRunner, RejectsNulInArgument) {
    const auto r = RunProcess(System32(L"cmd.exe"), {std::string("a\0b", 3)});
    EXPECT_EQ(r.error, ProcessError::InvalidArgument);
}

TEST(ProcessRunner, LargeOutputIsDrainedAndTruncated) {
    ProcessOptions opt;
    opt.maxOutputBytes = 1024;
    opt.timeout = std::chrono::seconds(30);
    const auto r = RunProcess(System32(L"cmd.exe"),
                              {"/c", "type", System32(L"drivers\\etc\\services").string()}, opt);
    EXPECT_EQ(r.error, ProcessError::None);
    EXPECT_LE(r.stdoutText.size(), 1024u);
    EXPECT_TRUE(r.outputTruncated);
}