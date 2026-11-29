#pragma once
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>

namespace adl::performance {

struct CpuTimes {
    std::uint64_t idle = 0;
    std::uint64_t kernel = 0;  // включает idle (как в GetSystemTimes)
    std::uint64_t user = 0;
};

// Загрузка CPU хоста между двумя замерами; пусто, если данных недостаточно.
std::optional<double> ComputeHostCpuPercent(const CpuTimes& prev, const CpuTimes& cur);

// Доля процессорного времени процессов от всей мощности (все логические процессоры), в процентах.
std::optional<double> ComputeProcessCpuPercent(std::uint64_t cpuDelta100ns,
                                               std::uint64_t elapsed100ns, int logicalCpus);

struct Metric {
    std::optional<double> value;  // пусто = недоступно
    std::string source;
    std::string note;
};

struct PerformanceSnapshot {
    Metric hostCpuPercent;
    Metric hostRamUsedMb;
    Metric hostRamTotalMb;
    Metric emulatorCpuPercent;
    Metric emulatorRamMb;
    Metric emulatorGpuPercent;
    Metric emulatorFps;
    Metric hardwareTemperature;
    std::size_t emulatorProcessCount = 0;
    std::string emulatorStatus;
};

class PerformanceMonitor {
public:
    // processName: имя исполняемого файла плеера эмулятора.
    explicit PerformanceMonitor(std::wstring processName = L"HD-Player.exe");
    ~PerformanceMonitor();
    PerformanceMonitor(const PerformanceMonitor&) = delete;
    PerformanceMonitor& operator=(const PerformanceMonitor&) = delete;

    // CPU и GPU считаются как среднее с предыдущего вызова (первый вызов может вернуть «недоступно»).
    PerformanceSnapshot Sample();

private:
    struct Impl;
    std::unique_ptr<Impl> m_impl;
};

}  // namespace adl::performance