#pragma once
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace adl::adb {

struct AdbLocatorOptions {
    std::filesystem::path configuredPath;        // путь из конфигурации пользователя
    std::filesystem::path bluestacksInstallDir;  // если пусто и useRegistry: из реестра
    std::filesystem::path androidSdkRoot;        // если пусто и useEnvironment: из ANDROID_SDK_ROOT/ANDROID_HOME
    bool useRegistry = true;
    bool useEnvironment = true;                  // переменные окружения SDK и каталоги PATH
};

struct AdbLocation {
    std::filesystem::path path;
    std::string source;  // config | bluestacks | android-sdk | PATH
};

struct AdbLocateResult {
    std::optional<AdbLocation> found;
    std::vector<std::string> attempts;  // что проверялось (для журнала и диагностики)
    bool Ok() const { return found.has_value(); }
};

AdbLocateResult LocateAdb(const AdbLocatorOptions& options = {});

}  // namespace adl::adb