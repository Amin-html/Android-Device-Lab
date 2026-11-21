#pragma once
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace adl::adb {

struct AdbDevice {
    std::string serial;
    std::string state;                              // device, offline, unauthorized, ...
    std::map<std::string, std::string> attributes;  // product, model, device, transport_id
    bool IsOnline() const { return state == "device"; }
};

struct ScreenSize {
    int width = 0;
    int height = 0;
};

std::string Trim(std::string_view s);

// Вывод `adb devices -l`.
std::vector<AdbDevice> ParseDevices(std::string_view output);

// Вывод `wm size`; Override size имеет приоритет над Physical size.
std::optional<ScreenSize> ParseWmSize(std::string_view output);

// Вывод `wm density`; Override density имеет приоритет над Physical density.
std::optional<int> ParseWmDensity(std::string_view output);

// Вывод `cat /proc/meminfo`: значение MemTotal в килобайтах.
std::optional<std::uint64_t> ParseMemTotalKb(std::string_view output);

// Вывод `pm list packages`: только корректные имена пакетов.
std::vector<std::string> ParsePackageList(std::string_view output);

}  // namespace adl::adb