#pragma once
#include <filesystem>
#include <string>
#include <vector>

namespace adl::settings {

struct BackupResult {
    std::vector<std::filesystem::path> files;  // созданные копии
    std::string error;
    bool Ok() const { return error.empty() && !files.empty(); }
};

// Локальное время в виде yyyymmdd-HHMMSS.
std::string MakeTimestamp();

// Копирует каждый файл в backupDir как <имя>.<timestamp>.bak и сверяет содержимое.
// Сначала проверяет, что все исходные файлы существуют: если нет, ничего не создаётся.
// Существующие копии не перезаписываются (добавляется суффикс -1, -2, ...).
BackupResult BackupFiles(const std::vector<std::filesystem::path>& sources,
                         const std::filesystem::path& backupDir, const std::string& timestamp);

}  // namespace adl::settings