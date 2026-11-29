#include <gtest/gtest.h>

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <chrono>
#include <filesystem>
#include <string>
#include <thread>

#include "performance/PerformanceMonitor.h"

using namespace adl::performance;
using namespace std::chrono_literals;

TEST(Performance, HostCpuPercentFromDeltas) {
    const CpuTimes prev{0, 0, 0};
    CpuTimes cur;
    cur.idle = 50;
    cur.kernel = 60;  // включает idle
    cur.user = 40;
    const auto percent = ComputeHostCpuPercent(prev, cur);
    ASSERT_TRUE(percent.has_value());
    EXPECT_NEAR(*percent, 50.0, 1e-9);
}

TEST(Performance, HostCpuPercentRejectsInvalidInput) {
    CpuTimes a;
    a.idle = 10;
    a.kernel = 20;
    a.user = 10;
    EXPECT_FALSE(ComputeHostCpuPercent(a, a).has_value());  // нет времени между замерами
    CpuTimes earlier;
    EXPECT_FALSE(ComputeHostCpuPercent(a, earlier).has_value());  // счётчики пошли назад
}

TEST(Performance, ProcessCpuPercent) {
    const auto percent = ComputeProcessCpuPercent(50000000ull, 100000000ull, 4);
    ASSERT_TRUE(percent.has_value());
    EXPECT_NEAR(*percent, 12.5, 1e-9);
    EXPECT_NEAR(*ComputeProcessCpuPercent(900000000ull, 100000000ull, 2), 100.0, 1e-9);  // ограничение сверху
    EXPECT_FALSE(ComputeProcessCpuPercent(1, 0, 4).has_value());
    EXPECT_FALSE(ComputeProcessCpuPercent(1, 1, 0).has_value());
}

TEST(Performance, MonitorSamplesHostMemory) {
    PerformanceMonitor monitor;
    std::this_thread::sleep_for(150ms);
    const auto snap = monitor.Sample();
    ASSERT_TRUE(snap.hostRamTotalMb.value.has_value());
    EXPECT_GT(*snap.hostRamTotalMb.value, 1024.0);
    ASSERT_TRUE(snap.hostRamUsedMb.value.has_value());
    EXPECT_LE(*snap.hostRamUsedMb.value, *snap.hostRamTotalMb.value);
    if (snap.hostCpuPercent.value) {
        EXPECT_GE(*snap.hostCpuPercent.value, 0.0);
        EXPECT_LE(*snap.hostCpuPercent.value, 100.0);
    }
}

TEST(Performance, MonitorReportsMissingEmulatorProcess) {
    PerformanceMonitor monitor(L"definitely-not-running-1234.exe");
    const auto snap = monitor.Sample();
    EXPECT_EQ(snap.emulatorProcessCount, 0u);
    EXPECT_NE(snap.emulatorStatus.find("not running"), std::string::npos);
    EXPECT_FALSE(snap.emulatorRamMb.value.has_value());
    EXPECT_FALSE(snap.emulatorCpuPercent.value.has_value());
    EXPECT_FALSE(snap.emulatorGpuPercent.value.has_value());
}

TEST(Performance, MonitorSamplesAKnownProcess) {
    wchar_t buffer[MAX_PATH];
    const DWORD n = GetModuleFileNameW(nullptr, buffer, MAX_PATH);
    ASSERT_NE(n, 0u);
    const auto name = std::filesystem::path(std::wstring(buffer, n)).filename().wstring();

    PerformanceMonitor monitor(name);
    std::this_thread::sleep_for(120ms);
    monitor.Sample();
    std::this_thread::sleep_for(120ms);
    const auto snap = monitor.Sample();
    EXPECT_GE(snap.emulatorProcessCount, 1u);
    EXPECT_EQ(snap.emulatorStatus.find("not running"), std::string::npos);
    ASSERT_TRUE(snap.emulatorRamMb.value.has_value());
    EXPECT_GT(*snap.emulatorRamMb.value, 1.0);
}

TEST(Performance, UnsupportedMetricsExplainWhy) {
    PerformanceMonitor monitor;
    const auto snap = monitor.Sample();
    EXPECT_FALSE(snap.emulatorFps.value.has_value());
    EXPECT_FALSE(snap.emulatorFps.note.empty());
    EXPECT_FALSE(snap.hardwareTemperature.value.has_value());
    EXPECT_FALSE(snap.hardwareTemperature.note.empty());
}