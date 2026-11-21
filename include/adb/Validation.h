#pragma once
#include <string_view>

namespace adl::adb {

namespace detail {
inline bool IsAlpha(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }
inline bool IsDigit(char c) { return c >= '0' && c <= '9'; }
}  // namespace detail

// Допустимый serial устройства: буквы, цифры, '.', ':', '-', '_' (например 127.0.0.1:5555,
// emulator-5554). Не может начинаться с '-', чтобы не быть принятым за опцию.
inline bool IsValidSerial(std::string_view s) {
    if (s.empty() || s.size() > 64 || s.front() == '-') {
        return false;
    }
    for (const char c : s) {
        const bool ok = detail::IsAlpha(c) || detail::IsDigit(c) || c == '.' || c == ':' ||
                        c == '-' || c == '_';
        if (!ok) {
            return false;
        }
    }
    return true;
}

// Android package name: минимум два сегмента через '.', каждый начинается с буквы,
// далее буквы, цифры, '_' (например com.dts.freefireth).
inline bool IsValidPackageName(std::string_view s) {
    if (s.empty() || s.size() > 255) {
        return false;
    }
    bool segmentStart = true;
    int segments = 0;
    for (const char c : s) {
        if (c == '.') {
            if (segmentStart) {
                return false;
            }
            segmentStart = true;
            continue;
        }
        if (segmentStart) {
            if (!detail::IsAlpha(c)) {
                return false;
            }
            segmentStart = false;
            ++segments;
        } else if (!(detail::IsAlpha(c) || detail::IsDigit(c) || c == '_')) {
            return false;
        }
    }
    return !segmentStart && segments >= 2;
}

}  // namespace adl::adb