#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>
#include <thread>

#include "performance/PerformanceMonitor.h"

namespace {

std::string Fmt(const adl::performance::Metric& m, const char* unit, int precision = 1) {
    if (!m.value) {
        return "n/a";
    }
    std::ostringstream out;
    out << std::fixed << std::setprecision(precision) << *m.value << unit;
    return out.str();
}

}  // namespace

// Использование: adl_perf [интервал_сек=2] [число_замеров=5]
int main(int argc, char** argv) {
    int intervalSec = 2;
    int count = 5;
    if (argc > 1) {
        intervalSec = std::clamp(std::atoi(argv[1]), 1, 60);
    }
    if (argc > 2) {
        count = std::clamp(std::atoi(argv[2]), 1, 120);
    }

    adl::performance::PerformanceMonitor monitor;
    adl::performance::PerformanceSnapshot last;
    std::cout << "Sampling every " << intervalSec << " s, " << count << " time(s)\n";
    for (int i = 1; i <= count; ++i) {
        std::this_thread::sleep_for(std::chrono::seconds(intervalSec));
        last = monitor.Sample();
        std::cout << "[" << i << "] host CPU " << Fmt(last.hostCpuPercent, "%") << " | RAM "
                  << Fmt(last.hostRamUsedMb, "", 0) << "/" << Fmt(last.hostRamTotalMb, " MB", 0)
                  << " | emulator " << last.emulatorStatus << " | CPU " << Fmt(last.emulatorCpuPercent, "%")
                  << " | RAM " << Fmt(last.emulatorRamMb, " MB", 0) << " | GPU "
                  << Fmt(last.emulatorGpuPercent, "%") << "\n";
    }
    std::cout << "\nNotes:\n";
    std::cout << "  CPU (emulator): " << last.emulatorCpuPercent.note << "\n";
    std::cout << "  GPU (emulator): " << last.emulatorGpuPercent.note << "\n";
    std::cout << "  FPS:            " << last.emulatorFps.note << "\n";
    std::cout << "  Temperature:    " << last.hardwareTemperature.note << "\n";
    return 0;
}