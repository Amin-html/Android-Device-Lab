#include "emulator/VmInfoParsers.h"

#include <charconv>
#include <map>
#include <system_error>
#include <utility>

namespace adl::emulator {
namespace {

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

std::vector<std::string> SplitCommaKeepEmpty(const std::string& s) {
    std::vector<std::string> parts;
    std::size_t start = 0;
    for (;;) {
        const auto comma = s.find(',', start);
        if (comma == std::string::npos) {
            parts.push_back(s.substr(start));
            break;
        }
        parts.push_back(s.substr(start, comma - start));
        start = comma + 1;
    }
    return parts;
}

std::optional<std::uint32_t> ToUint(const std::string& s) {
    if (s.empty()) {
        return std::nullopt;
    }
    std::uint32_t v = 0;
    const auto [ptr, ec] = std::from_chars(s.data(), s.data() + s.size(), v);
    if (ec != std::errc() || ptr != s.data() + s.size()) {
        return std::nullopt;
    }
    return v;
}

std::string Unquote(std::string s) {
    if (s.size() >= 2 && s.front() == '"' && s.back() == '"') {
        return s.substr(1, s.size() - 2);
    }
    return s;
}

}  // namespace

std::vector<VmListEntry> ParseVmList(std::string_view output) {
    std::vector<VmListEntry> entries;
    for (const auto& line : SplitLines(output)) {
        if (line.size() < 2 || line.front() != '"') {
            continue;
        }
        const auto close = line.find('"', 1);
        if (close == std::string::npos || close == 1) {
            continue;
        }
        VmListEntry entry;
        entry.name = line.substr(1, close - 1);
        const auto open = line.find('{', close);
        const auto end = line.find('}', close);
        if (open != std::string::npos && end != std::string::npos && end > open) {
            entry.uuid = line.substr(open + 1, end - open - 1);
        }
        entries.push_back(std::move(entry));
    }
    return entries;
}

std::optional<VmInfo> ParseVmInfo(std::string_view machineReadable) {
    std::map<std::string, std::string> values;
    std::vector<std::string> forwardings;
    for (const auto& line : SplitLines(machineReadable)) {
        const auto eq = line.find('=');
        if (eq == std::string::npos || eq == 0) {
            continue;
        }
        const std::string key = line.substr(0, eq);
        const std::string value = Unquote(Trim(std::string_view(line).substr(eq + 1)));
        if (key.rfind("Forwarding(", 0) == 0) {
            forwardings.push_back(value);
        } else {
            values[key] = value;
        }
    }

    const auto name = values.find("name");
    if (name == values.end() || name->second.empty()) {
        return std::nullopt;
    }
    VmInfo info;
    info.name = name->second;
    if (const auto it = values.find("VMState"); it != values.end()) {
        info.state = it->second;
    }
    if (const auto it = values.find("memory"); it != values.end()) {
        info.memoryMb = ToUint(it->second);
    }
    if (const auto it = values.find("cpus"); it != values.end()) {
        info.cpus = ToUint(it->second);
    }
    if (const auto it = values.find("vram"); it != values.end()) {
        info.vramMb = ToUint(it->second);
    }

    // Правило: имя,протокол,host_ip,host_port,guest_ip,guest_port
    for (const auto& forwarding : forwardings) {
        const auto parts = SplitCommaKeepEmpty(forwarding);
        if (parts.size() < 6 || parts[1] != "tcp") {
            continue;
        }
        const auto host = ToUint(parts[3]);
        const auto guest = ToUint(parts[5]);
        if (host && guest && *guest == static_cast<std::uint32_t>(kAndroidAdbGuestPort) &&
            *host >= 1 && *host <= 65535) {
            info.adbHostPort = static_cast<int>(*host);
            break;
        }
    }
    return info;
}

}  // namespace adl::emulator