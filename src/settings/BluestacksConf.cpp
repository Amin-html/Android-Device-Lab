#include "settings/BluestacksConf.h"

#include <charconv>
#include <cstdint>
#include <fstream>
#include <iterator>
#include <system_error>
#include <utility>

namespace adl::settings {
namespace {

std::string Trim(std::string_view s) {
    auto isSpace = [](char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; };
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

}  // namespace

BluestacksConf BluestacksConf::Parse(std::string_view text) {
    BluestacksConf conf;
    std::size_t start = 0;
    while (start <= text.size()) {
        const auto end = text.find('\n', start);
        const std::size_t stop = (end == std::string_view::npos) ? text.size() : end;
        const std::string line = Trim(text.substr(start, stop - start));
        if (!line.empty() && line.front() != '#' && line.front() != ';') {
            const auto eq = line.find('=');
            if (eq != std::string::npos && eq > 0) {
                std::string key = Trim(std::string_view(line).substr(0, eq));
                std::string value = Trim(std::string_view(line).substr(eq + 1));
                if (value.size() >= 2 && value.front() == '"' && value.back() == '"') {
                    value = value.substr(1, value.size() - 2);
                }
                if (!key.empty()) {
                    conf.m_values[std::move(key)] = std::move(value);
                }
            }
        }
        if (end == std::string_view::npos) {
            break;
        }
        start = end + 1;
    }
    return conf;
}

std::optional<BluestacksConf> BluestacksConf::Load(const std::filesystem::path& path,
                                                   std::string* error) {
    constexpr std::uintmax_t kMaxSize = 8 * 1024 * 1024;
    std::error_code ec;
    const auto size = std::filesystem::file_size(path, ec);
    if (ec) {
        if (error) {
            *error = "cannot read " + path.string() + ": " + ec.message();
        }
        return std::nullopt;
    }
    if (size > kMaxSize) {
        if (error) {
            *error = "bluestacks.conf is unexpectedly large";
        }
        return std::nullopt;
    }
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        if (error) {
            *error = "cannot open " + path.string();
        }
        return std::nullopt;
    }
    const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    return Parse(text);
}

std::optional<std::string> BluestacksConf::Get(const std::string& key) const {
    const auto it = m_values.find(key);
    if (it == m_values.end()) {
        return std::nullopt;
    }
    return it->second;
}

std::optional<std::string> BluestacksConf::GetInstance(const std::string& instance,
                                                       const std::string& key) const {
    return Get("bst.instance." + instance + "." + key);
}

std::optional<int> BluestacksConf::GetInstanceInt(const std::string& instance,
                                                  const std::string& key) const {
    const auto value = GetInstance(instance, key);
    if (!value || value->empty()) {
        return std::nullopt;
    }
    int parsed = 0;
    const auto [ptr, ec] = std::from_chars(value->data(), value->data() + value->size(), parsed);
    if (ec != std::errc() || ptr != value->data() + value->size()) {
        return std::nullopt;
    }
    return parsed;
}

}  // namespace adl::settings