#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace adl::emulator {

// Гостевой порт ADB в Android по умолчанию: правило проброса на него даёт порт на хосте.
constexpr int kAndroidAdbGuestPort = 5555;

struct VmListEntry {
    std::string name;
    std::string uuid;
};

struct VmInfo {
    std::string name;
    std::string state;                     // VMState: running, poweroff, ...
    std::optional<std::uint32_t> memoryMb; // значение memory (VirtualBox-формат, обычно МБ)
    std::optional<std::uint32_t> cpus;
    std::optional<std::uint32_t> vramMb;
    std::optional<int> adbHostPort;        // host-порт, проброшенный на guest tcp 5555
};

// Вывод `BstkVMMgr list vms` / `list runningvms`: строки вида "name" {uuid}.
std::vector<VmListEntry> ParseVmList(std::string_view output);

// Вывод `BstkVMMgr showvminfo <name> --machinereadable`.
std::optional<VmInfo> ParseVmInfo(std::string_view machineReadable);

}  // namespace adl::emulator