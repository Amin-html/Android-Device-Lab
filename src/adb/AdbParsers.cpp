#include "adb/AdbParsers.h"

#include <charconv>
#include <system_error>

#include "adb/Validation.h"

namespace adl::adb {

std::string Trim(std::string_view s) {
    auto isSpace = [](char c) {
        return c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '\v' || c == '\f';
    };
    std::size_t b = 0;
    std::size_t e = s.size();
    while (b < e && isSpace(s[b])) {
        ++b;
    }
    while (e > b && isSpace(s[e - 1])) {
        --e;
    }
    return std::string(s.substr(b, e - b));
}

namespace {

std::vector<std::string> SplitLines(std::string_view text) {
    std::vector<std::string> lines;
    std::size_t start = 0;
    while (start <= text.size()) {
        const auto end = text.find('\n', start);
        const std::size_t stop = (end == std::string_view::npos) ? text.size() : end;
        lines.push_back(Trim(text.substr(start, stop - start)));
        if (end == std::string_view::npos) {
            break;
        }
        start = end + 1;
    }
    return lines;
}

std::vector<std::string> SplitWhitespace(const std::string& line) {
    std::vector<std::string> tokens;
    std::size_t i = 0;
    while (i < line.size()) {
        while (i < line.size() && (line[i] == ' ' || line[i] == '\t')) {
            ++i;
        }
        const std::size_t start = i;
        while (i < line.size() && line[i] != ' ' && line[i] != '\t') {
            ++i;
        }
        if (i > start) {
            tokens.push_back(line.substr(start, i - start));
        }
    }
    return tokens;
}

std::optional<long long> ParseNumber(std::string_view s) {
    if (s.empty()) {
        return std::nullopt;
    }
    long long value = 0;
    const auto [ptr, ec] = std::from_chars(s.data(), s.data() + s.size(), value);
    if (ec != std::errc() || ptr != s.data() + s.size()) {
        return std::nullopt;
    }
    return value;
}

std::optional<std::string> ValueAfterPrefix(const std::vector<std::string>& lines,
                                            std::string_view prefix) {
    for (const auto& line : lines) {
        if (line.rfind(prefix, 0) == 0) {
            return Trim(std::string_view(line).substr(prefix.size()));
        }
    }
    return std::nullopt;
}

std::optional<ScreenSize> ParseSizeValue(const std::string& value) {
    const auto x = value.find('x');
    if (x == std::string::npos) {
        return std::nullopt;
    }
    const auto w = ParseNumber(Trim(std::string_view(value).substr(0, x)));
    const auto h = ParseNumber(Trim(std::string_view(value).substr(x + 1)));
    if (!w || !h || *w <= 0 || *h <= 0) {
        return std::nullopt;
    }
    return ScreenSize{static_cast<int>(*w), static_cast<int>(*h)};
}

}  // namespace

std::vector<AdbDevice> ParseDevices(std::string_view output) {
    std::vector<AdbDevice> devices;
    for (const auto& line : SplitLines(output)) {
        if (line.empty() || line.front() == '*' || line.rfind("List of devices", 0) == 0) {
            continue;
        }
        const auto tokens = SplitWhitespace(line);
        if (tokens.size() < 2) {
            continue;
        }
        AdbDevice device;
        device.serial = tokens[0];
        device.state = tokens[1];
        for (std::size_t i = 2; i < tokens.size(); ++i) {
            const auto colon = tokens[i].find(':');
            if (colon != std::string::npos && colon > 0) {
                device.attributes[tokens[i].substr(0, colon)] = tokens[i].substr(colon + 1);
            }
        }
        devices.push_back(std::move(device));
    }
    return devices;
}

std::optional<ScreenSize> ParseWmSize(std::string_view output) {
    const auto lines = SplitLines(output);
    for (const char* prefix : {"Override size:", "Physical size:"}) {
        if (const auto value = ValueAfterPrefix(lines, prefix)) {
            if (const auto size = ParseSizeValue(*value)) {
                return size;
            }
        }
    }
    return std::nullopt;
}

std::optional<int> ParseWmDensity(std::string_view output) {
    const auto lines = SplitLines(output);
    for (const char* prefix : {"Override density:", "Physical density:"}) {
        if (const auto value = ValueAfterPrefix(lines, prefix)) {
            if (const auto n = ParseNumber(*value); n && *n > 0 && *n < 10000) {
                return static_cast<int>(*n);
            }
        }
    }
    return std::nullopt;
}

std::optional<std::uint64_t> ParseMemTotalKb(std::string_view output) {
    const auto lines = SplitLines(output);
    const auto value = ValueAfterPrefix(lines, "MemTotal:");
    if (!value) {
        return std::nullopt;
    }
    std::size_t n = 0;
    while (n < value->size() && (*value)[n] >= '0' && (*value)[n] <= '9') {
        ++n;
    }
    const auto number = ParseNumber(std::string_view(*value).substr(0, n));
    if (!number || *number < 0) {
        return std::nullopt;
    }
    return static_cast<std::uint64_t>(*number);
}

std::vector<std::string> ParsePackageList(std::string_view output) {
    std::vector<std::string> packages;
    constexpr std::string_view kPrefix = "package:";
    for (const auto& line : SplitLines(output)) {
        if (line.rfind(kPrefix, 0) != 0) {
            continue;
        }
        const std::string name = Trim(std::string_view(line).substr(kPrefix.size()));
        if (IsValidPackageName(name)) {
            packages.push_back(name);
        }
    }
    return packages;
}

}  // namespace adl::adb