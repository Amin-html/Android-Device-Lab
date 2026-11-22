#pragma once
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace adl::core {

struct LaunchResult {
    bool ok = false;
    std::uint32_t pid = 0;
    std::string error;
};

// Запускает процесс отдельно от приложения: без ожидания, без перехвата вывода, без shell.
// Аргументы передаются списком в UTF-8.
LaunchResult StartDetached(const std::filesystem::path& executable,
                           const std::vector<std::string>& args,
                           const std::filesystem::path& workingDirectory = {});

// PID всех процессов с данным именем файла (без учёта регистра), например L"HD-Player.exe".
std::vector<std::uint32_t> FindProcessIds(const std::wstring& exeName);

}  // namespace adl::core