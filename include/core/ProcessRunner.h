#pragma once
#include <chrono>
#include <cstddef>
#include <filesystem>
#include <string>
#include <vector>

namespace adl::core {

enum class ProcessError {
    None,
    InvalidArgument,  // пустой путь, некорректный аргумент, неположительный таймаут
    StartFailed,      // CreateProcessW не смог запустить процесс
    Timeout,          // процесс не завершился вовремя и был принудительно остановлен
    IoError           // ошибка ожидания процесса
};

struct ProcessOptions {
    std::chrono::milliseconds timeout{10000};
    std::filesystem::path workingDirectory;           // пусто = текущая
    std::size_t maxOutputBytes = 4 * 1024 * 1024;    // лимит на stdout и stderr по отдельности
};

struct ProcessResult {
    ProcessError error = ProcessError::None;
    unsigned long exitCode = 0;  // значим только при error == None
    std::string stdoutText;
    std::string stderrText;
    bool outputTruncated = false;
    std::string message;         // описание проблемы (ошибка запуска, таймаут, ненулевой код)

    bool Ok() const { return error == ProcessError::None && exitCode == 0; }
};

// Запускает executable (полный путь) с аргументами списком, без shell.
// Аргументы передаются в UTF-8. При таймауте завершается только сам процесс (не его потомки).
ProcessResult RunProcess(const std::filesystem::path& executable,
                         const std::vector<std::string>& args,
                         const ProcessOptions& options = {});

}  // namespace adl::core