#pragma once
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace adl::emulator {

struct BluestacksInstall {
    std::filesystem::path installDir;       // HKLM\SOFTWARE\BlueStacks_nxt\InstallDir
    std::filesystem::path dataDir;          // DataDir
    std::filesystem::path userDefinedDir;   // UserDefinedDir
    std::string version;                    // Version
    std::filesystem::path playerExe;        // HD-Player.exe
    std::filesystem::path vmManagerExe;     // BstkVMMgr.exe
    std::filesystem::path adbExe;           // HD-Adb.exe
};

struct DetectResult {
    std::optional<BluestacksInstall> install;
    std::vector<std::string> problems;  // что не найдено
    bool Ok() const { return install.has_value(); }
};

// Читает установку из реестра и проверяет наличие нужных файлов.
DetectResult DetectBluestacks();

// Проверка заданного каталога установки (без реестра).
DetectResult InspectBluestacksDir(const std::filesystem::path& installDir,
                                  const std::string& version = {});

}  // namespace adl::emulator