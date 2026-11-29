#include "performance/PerformanceMonitor.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <pdh.h>
#include <pdhmsg.h>
#include <psapi.h>

#include <algorithm>
#include <chrono>
#include <map>
#include <ratio>
#include <utility>
#include <vector>

#include "core/ProcessLauncher.h"

namespace adl::performance {
namespace {

constexpr double kBytesPerMb = 1024.0 * 1024.0;

std::uint64_t ToU64(const FILETIME& f) {
    return (static_cast<std::uint64_t>(f.dwHighDateTime) << 32) | f.dwLowDateTime;
}

double Clamp(double v) { return std::clamp(v, 0.0, 100.0); }

Metric Make(std::optional<double> value, std::string source, std::string note = {}) {
    Metric m;
    m.value = value;
    m.source = std::move(source);
    m.note = std::move(note);
    return m;
}

bool ReadHostTimes(CpuTimes& out) {
    FILETIME idle{};
    FILETIME kernel{};
    FILETIME user{};
    if (!GetSystemTimes(&idle, &kernel, &user)) {
        return false;
    }
    out.idle = ToU64(idle);
    out.kernel = ToU64(kernel);
    out.user = ToU64(user);
    return true;
}

}  // namespace

std::optional<double> ComputeHostCpuPercent(const CpuTimes& prev, const CpuTimes& cur) {
    if (cur.idle < prev.idle || cur.kernel < prev.kernel || cur.user < prev.user) {
        return std::nullopt;
    }
    const double idle = static_cast<double>(cur.idle - prev.idle);
    const double total =
        static_cast<double>(cur.kernel - prev.kernel) + static_cast<double>(cur.user - prev.user);
    if (total <= 0.0) {
        return std::nullopt;
    }
    return Clamp((total - idle) / total * 100.0);
}

std::optional<double> ComputeProcessCpuPercent(std::uint64_t cpuDelta100ns,
                                               std::uint64_t elapsed100ns, int logicalCpus) {
    if (elapsed100ns == 0 || logicalCpus <= 0) {
        return std::nullopt;
    }
    return Clamp(static_cast<double>(cpuDelta100ns) /
                 (static_cast<double>(elapsed100ns) * logicalCpus) * 100.0);
}

struct PerformanceMonitor::Impl {
    std::wstring processName;
    int logicalCpus = 1;

    CpuTimes prevHost{};
    bool hasPrevHost = false;

    std::map<std::uint32_t, std::uint64_t> prevProcessCpu;  // pid -> kernel+user (100 нс)
    std::chrono::steady_clock::time_point prevTime{};
    bool hasPrevTime = false;

    PDH_HQUERY query = nullptr;
    PDH_HCOUNTER gpuCounter = nullptr;
    bool gpuAvailable = false;
};

PerformanceMonitor::PerformanceMonitor(std::wstring processName) : m_impl(std::make_unique<Impl>()) {
    auto& s = *m_impl;
    s.processName = std::move(processName);
    s.logicalCpus = static_cast<int>(GetActiveProcessorCount(ALL_PROCESSOR_GROUPS));
    if (s.logicalCpus <= 0) {
        s.logicalCpus = 1;
    }
    if (ReadHostTimes(s.prevHost)) {
        s.hasPrevHost = true;
    }
    s.prevTime = std::chrono::steady_clock::now();
    s.hasPrevTime = true;

    if (PdhOpenQueryW(nullptr, 0, &s.query) == ERROR_SUCCESS) {
        if (PdhAddEnglishCounterW(s.query, L"\\GPU Engine(*)\\Utilization Percentage", 0,
                                  &s.gpuCounter) == ERROR_SUCCESS &&
            PdhCollectQueryData(s.query) == ERROR_SUCCESS) {
            s.gpuAvailable = true;
        }
    }
}

PerformanceMonitor::~PerformanceMonitor() {
    if (m_impl && m_impl->query) {
        PdhCloseQuery(m_impl->query);
    }
}

namespace {

// Самый загруженный GPU-движок среди движков процессов эмулятора.
std::optional<double> SampleGpu(PDH_HQUERY query, PDH_HCOUNTER counter,
                                const std::vector<std::uint32_t>& pids) {
    if (pids.empty() || PdhCollectQueryData(query) != ERROR_SUCCESS) {
        return std::nullopt;
    }
    DWORD bufferSize = 0;
    DWORD itemCount = 0;
    PDH_STATUS status =
        PdhGetFormattedCounterArrayW(counter, PDH_FMT_DOUBLE, &bufferSize, &itemCount, nullptr);
    if (status != PDH_MORE_DATA || bufferSize == 0) {
        return std::nullopt;
    }
    std::vector<unsigned char> buffer(bufferSize);
    auto* items = reinterpret_cast<PDH_FMT_COUNTERVALUE_ITEM_W*>(buffer.data());
    status = PdhGetFormattedCounterArrayW(counter, PDH_FMT_DOUBLE, &bufferSize, &itemCount, items);
    if (status != ERROR_SUCCESS) {
        return std::nullopt;
    }

    std::vector<std::wstring> tags;
    for (const auto pid : pids) {
        tags.push_back(L"pid_" + std::to_wstring(pid) + L"_");
    }
    std::optional<double> best;
    for (DWORD i = 0; i < itemCount; ++i) {
        const auto cstatus = items[i].FmtValue.CStatus;
        if (cstatus != PDH_CSTATUS_VALID_DATA && cstatus != PDH_CSTATUS_NEW_DATA) {
            continue;
        }
        const std::wstring name = items[i].szName ? items[i].szName : L"";
        for (const auto& tag : tags) {
            if (name.find(tag) != std::wstring::npos) {
                best = std::max(best.value_or(0.0), items[i].FmtValue.doubleValue);
                break;
            }
        }
    }
    return best;
}

}  // namespace

PerformanceSnapshot PerformanceMonitor::Sample() {
    auto& s = *m_impl;
    PerformanceSnapshot snap;
    const auto now = std::chrono::steady_clock::now();

    // ---- CPU хоста ----
    CpuTimes cur{};
    if (ReadHostTimes(cur)) {
        std::optional<double> percent;
        if (s.hasPrevHost) {
            percent = ComputeHostCpuPercent(s.prevHost, cur);
        }
        s.prevHost = cur;
        s.hasPrevHost = true;
        snap.hostCpuPercent =
            Make(percent, "Windows GetSystemTimes",
                 percent ? "Average since the previous sample" : "Needs two samples with some time between them");
    } else {
        snap.hostCpuPercent = Make(std::nullopt, "n/a", "GetSystemTimes failed");
    }

    // ---- Память хоста ----
    MEMORYSTATUSEX mem{};
    mem.dwLength = sizeof(mem);
    if (GlobalMemoryStatusEx(&mem)) {
        snap.hostRamTotalMb = Make(mem.ullTotalPhys / kBytesPerMb, "Windows GlobalMemoryStatusEx");
        snap.hostRamUsedMb =
            Make((mem.ullTotalPhys - mem.ullAvailPhys) / kBytesPerMb, "Windows GlobalMemoryStatusEx");
    } else {
        snap.hostRamTotalMb = Make(std::nullopt, "n/a", "GlobalMemoryStatusEx failed");
        snap.hostRamUsedMb = Make(std::nullopt, "n/a", "GlobalMemoryStatusEx failed");
    }

    // ---- Процессы эмулятора ----
    const auto pids = core::FindProcessIds(s.processName);
    snap.emulatorProcessCount = pids.size();

    std::uint64_t elapsed100ns = 0;
    if (s.hasPrevTime) {
        elapsed100ns = static_cast<std::uint64_t>(
            std::chrono::duration_cast<std::chrono::duration<long long, std::ratio<1, 10000000>>>(
                now - s.prevTime)
                .count());
    }
    s.prevTime = now;
    s.hasPrevTime = true;

    double workingSetMb = 0.0;
    std::uint64_t cpuDelta = 0;
    int matched = 0;
    std::size_t accessible = 0;
    std::map<std::uint32_t, std::uint64_t> currentCpu;
    for (const auto pid : pids) {
        HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
        if (!process) {
            continue;
        }
        ++accessible;
        FILETIME creation{};
        FILETIME exitTime{};
        FILETIME kernel{};
        FILETIME user{};
        if (GetProcessTimes(process, &creation, &exitTime, &kernel, &user)) {
            const std::uint64_t total = ToU64(kernel) + ToU64(user);
            currentCpu[pid] = total;
            const auto it = s.prevProcessCpu.find(pid);
            if (it != s.prevProcessCpu.end() && total >= it->second) {
                cpuDelta += total - it->second;
                ++matched;
            }
        }
        PROCESS_MEMORY_COUNTERS counters{};
        counters.cb = sizeof(counters);
        if (GetProcessMemoryInfo(process, &counters, sizeof(counters))) {
            workingSetMb += counters.WorkingSetSize / kBytesPerMb;
        }
        CloseHandle(process);
    }
    s.prevProcessCpu = std::move(currentCpu);

    if (pids.empty()) {
        snap.emulatorStatus = "not running (no emulator player process found)";
        snap.emulatorCpuPercent = Make(std::nullopt, "n/a", "Emulator player is not running");
        snap.emulatorRamMb = Make(std::nullopt, "n/a", "Emulator player is not running");
        snap.emulatorGpuPercent = Make(std::nullopt, "n/a", "Emulator player is not running");
    } else {
        snap.emulatorStatus = "running (" + std::to_string(pids.size()) + " process(es))";
        std::string extra;
        if (accessible < pids.size()) {
            extra = " (" + std::to_string(pids.size() - accessible) + " process(es) not accessible)";
        }
        if (accessible == 0) {
            snap.emulatorCpuPercent = Make(std::nullopt, "n/a", "Emulator processes are not accessible");
            snap.emulatorRamMb = Make(std::nullopt, "n/a", "Emulator processes are not accessible");
        } else {
            snap.emulatorRamMb = Make(workingSetMb, "Windows GetProcessMemoryInfo (working set)",
                                      "Sum over the emulator player processes" + extra);
            const auto percent = matched > 0 ? ComputeProcessCpuPercent(cpuDelta, elapsed100ns, s.logicalCpus)
                                             : std::nullopt;
            snap.emulatorCpuPercent =
                Make(percent, "Windows GetProcessTimes",
                     percent ? "Share of total CPU capacity (all logical processors), average since the previous sample" + extra
                             : "Needs two samples with some time between them");
        }
        if (s.gpuAvailable) {
            const auto gpu = SampleGpu(s.query, s.gpuCounter, pids);
            snap.emulatorGpuPercent =
                Make(gpu, "Windows performance counters (GPU Engine)",
                     gpu ? "Highest utilization among the GPU engines used by the emulator player"
                         : "No GPU engine counters for the emulator player yet (needs a second sample or no GPU use)");
        } else {
            snap.emulatorGpuPercent = Make(std::nullopt, "n/a", "GPU performance counters are not available on this system");
        }
    }

    snap.emulatorFps = Make(std::nullopt, "n/a",
                            "No supported interface exposes the emulator's frame rate; see the configured limit in diagnostics");
    snap.hardwareTemperature = Make(std::nullopt, "n/a",
                                    "Hardware temperature sensors are not read: no reliable supported source");
    return snap;
}

}  // namespace adl::performance