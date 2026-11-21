#include "adb/AdbLocator.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <cwchar>
#include <system_error>

namespace adl::adb {
namespace {

std::optional<std::wstring> GetEnv(const wchar_t* name) {
    const DWORD n = GetEnvironmentVariableW(name, nullptr, 0);
    if (n == 0) {
        return std::nullopt;
    }
    std::wstring value(n, L'\0');
    const DWORD got = GetEnvironmentVariableW(name, value.data(), n);
    if (got == 0 || got >= n) {
        return std::nullopt;
    }
    value.resize(got);
    return value;
}

std::optional<std::filesystem::path> ReadBlueStacksInstallDir() {
    constexpr DWORD flags = RRF_RT_REG_SZ | RRF_SUBKEY_WOW6464KEY;
    DWORD size = 0;
    if (RegGetValueW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\BlueStacks_nxt", L"InstallDir", flags,
                     nullptr, nullptr, &size) != ERROR_SUCCESS ||
        size < sizeof(wchar_t)) {
        return std::nullopt;
    }
    std::wstring buffer(size / sizeof(wchar_t), L'\0');
    if (RegGetValueW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\BlueStacks_nxt", L"InstallDir", flags,
                     nullptr, buffer.data(), &size) != ERROR_SUCCESS) {
        return std::nullopt;
    }
    buffer.resize(std::wcslen(buffer.c_str()));
    if (buffer.empty()) {
        return std::nullopt;
    }
    return std::filesystem::path(buffer);
}

}  // namespace

AdbLocateResult LocateAdb(const AdbLocatorOptions& options) {
    AdbLocateResult result;

    auto tryCandidate = [&](const std::filesystem::path& candidate, const char* source) {
        std::error_code ec;
        const bool ok = std::filesystem::is_regular_file(candidate, ec) && !ec;
        result.attempts.push_back(std::string(source) + ": " + candidate.string() +
                                  (ok ? " (found)" : " (not found)"));
        if (ok) {
            result.found = AdbLocation{candidate, source};
        }
        return ok;
    };

    // 1. Явный путь из конфигурации
    if (!options.configuredPath.empty() && tryCandidate(options.configuredPath, "config")) {
        return result;
    }

    // 2. Каталог установки BlueStacks (у BlueStacks собственный ADB: HD-Adb.exe)
    std::filesystem::path bluestacksDir = options.bluestacksInstallDir;
    if (bluestacksDir.empty() && options.useRegistry) {
        if (const auto fromRegistry = ReadBlueStacksInstallDir()) {
            bluestacksDir = *fromRegistry;
        } else {
            result.attempts.push_back("bluestacks: install directory not found in registry");
        }
    }
    if (!bluestacksDir.empty() && tryCandidate(bluestacksDir / "HD-Adb.exe", "bluestacks")) {
        return result;
    }

    // 3. Android SDK
    std::filesystem::path sdkRoot = options.androidSdkRoot;
    if (sdkRoot.empty() && options.useEnvironment) {
        if (const auto v = GetEnv(L"ANDROID_SDK_ROOT")) {
            sdkRoot = *v;
        } else if (const auto h = GetEnv(L"ANDROID_HOME")) {
            sdkRoot = *h;
        }
    }
    if (!sdkRoot.empty() && tryCandidate(sdkRoot / "platform-tools" / "adb.exe", "android-sdk")) {
        return result;
    }

    // 4. PATH (только абсолютные каталоги, текущая папка не просматривается)
    if (options.useEnvironment) {
        if (const auto pathVar = GetEnv(L"PATH")) {
            std::size_t start = 0;
            while (start <= pathVar->size()) {
                const auto end = pathVar->find(L';', start);
                const std::size_t stop = (end == std::wstring::npos) ? pathVar->size() : end;
                const std::filesystem::path dir(pathVar->substr(start, stop - start));
                if (!dir.empty() && dir.is_absolute() && tryCandidate(dir / "adb.exe", "PATH")) {
                    return result;
                }
                if (end == std::wstring::npos) {
                    break;
                }
                start = end + 1;
            }
        }
    }

    return result;
}

}  // namespace adl::adb