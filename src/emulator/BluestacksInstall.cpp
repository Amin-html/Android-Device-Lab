#include "emulator/BluestacksInstall.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <cwchar>
#include <system_error>
#include <utility>

namespace adl::emulator {
namespace {

std::optional<std::wstring> ReadRegString(const wchar_t* name) {
    constexpr DWORD flags = RRF_RT_REG_SZ | RRF_SUBKEY_WOW6464KEY;
    DWORD size = 0;
    if (RegGetValueW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\BlueStacks_nxt", name, flags, nullptr,
                     nullptr, &size) != ERROR_SUCCESS ||
        size < sizeof(wchar_t)) {
        return std::nullopt;
    }
    std::wstring buffer(size / sizeof(wchar_t), L'\0');
    if (RegGetValueW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\BlueStacks_nxt", name, flags, nullptr,
                     buffer.data(), &size) != ERROR_SUCCESS) {
        return std::nullopt;
    }
    buffer.resize(std::wcslen(buffer.c_str()));
    if (buffer.empty()) {
        return std::nullopt;
    }
    return buffer;
}

bool FileExists(const std::filesystem::path& p) {
    std::error_code ec;
    return std::filesystem::is_regular_file(p, ec) && !ec;
}

}  // namespace

DetectResult InspectBluestacksDir(const std::filesystem::path& installDir,
                                  const std::string& version) {
    DetectResult result;
    if (installDir.empty()) {
        result.problems.push_back("BlueStacks install directory is empty");
        return result;
    }
    BluestacksInstall install;
    install.installDir = installDir;
    install.version = version;
    install.playerExe = installDir / "HD-Player.exe";
    install.vmManagerExe = installDir / "BstkVMMgr.exe";
    install.adbExe = installDir / "HD-Adb.exe";

    for (const auto* file : {&install.playerExe, &install.vmManagerExe, &install.adbExe}) {
        if (!FileExists(*file)) {
            result.problems.push_back("not found: " + file->string());
        }
    }
    if (result.problems.empty()) {
        result.install = std::move(install);
    }
    return result;
}

DetectResult DetectBluestacks() {
    const auto installDir = ReadRegString(L"InstallDir");
    if (!installDir) {
        DetectResult result;
        result.problems.push_back(
            "BlueStacks is not installed: registry value "
            "HKLM\\SOFTWARE\\BlueStacks_nxt\\InstallDir was not found");
        return result;
    }
    std::string version;
    if (const auto v = ReadRegString(L"Version")) {
        version = std::filesystem::path(*v).string();
    }
    auto result = InspectBluestacksDir(std::filesystem::path(*installDir), version);
    if (result.install) {
        if (const auto d = ReadRegString(L"DataDir")) {
            result.install->dataDir = std::filesystem::path(*d);
        }
        if (const auto u = ReadRegString(L"UserDefinedDir")) {
            result.install->userDefinedDir = std::filesystem::path(*u);
        }
    }
    return result;
}

}  // namespace adl::emulator