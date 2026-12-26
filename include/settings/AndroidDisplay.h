#pragma once
#include <filesystem>
#include <optional>
#include <string>

#include "adb/AdbClient.h"

namespace adl::settings {

// Изменяемое состояние экрана Android. Пустое значение = заводское (override не задан).
struct DisplayState {
    std::optional<adb::ScreenSize> size;
    std::optional<int> dpi;
    std::optional<int> autoRotate;    // settings system accelerometer_rotation
    std::optional<int> userRotation;  // settings system user_rotation
};

struct DisplayRequest {
    std::optional<adb::ScreenSize> size;
    std::optional<int> dpi;
    std::optional<int> rotation;  // 0..3; автоповорот при этом выключается
};

struct DisplayResult {
    bool ok = false;
    std::string error;
    std::filesystem::path backupFile;
};

adb::AdbResult<DisplayState> ReadDisplayState(const adb::AdbClient& client, const std::string& serial);

// Сначала сохраняет текущее состояние в backupDir; без резервной копии ничего не меняет.
DisplayResult ApplyDisplay(const adb::AdbClient& client, const std::string& serial,
                           const DisplayRequest& request, const std::filesystem::path& backupDir,
                           const std::string& timestamp);

// Возвращает состояние из файла резервной копии (только для того же устройства).
DisplayResult RestoreDisplay(const adb::AdbClient& client, const std::string& serial,
                             const std::filesystem::path& backupFile);

}  // namespace adl::settings
