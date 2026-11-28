#include "settings/ConfigBackup.h"

#include <cstdio>
#include <ctime>
#include <fstream>
#include <system_error>

namespace adl::settings {
namespace {

namespace fs = std::filesystem;

bool SameContent(const fs::path& a, const fs::path& b) {
    std::error_code ec;
    if (fs::file_size(a, ec) != fs::file_size(b, ec) || ec) {
        return false;
    }
    std::ifstream fa(a, std::ios::binary);
    std::ifstream fb(b, std::ios::binary);
    if (!fa || !fb) {
        return false;
    }
    char bufA[4096];
    char bufB[4096];
    while (fa && fb) {
        fa.read(bufA, sizeof(bufA));
        fb.read(bufB, sizeof(bufB));
        if (fa.gcount() != fb.gcount()) {
            return false;
        }
        if (std::char_traits<char>::compare(bufA, bufB, static_cast<std::size_t>(fa.gcount())) != 0) {
            return false;
        }
    }
    return true;
}

}  // namespace

std::string MakeTimestamp() {
    const std::time_t now = std::time(nullptr);
    std::tm local{};
    localtime_s(&local, &now);
    char buffer[32];
    std::strftime(buffer, sizeof(buffer), "%Y%m%d-%H%M%S", &local);
    return buffer;
}

BackupResult BackupFiles(const std::vector<fs::path>& sources, const fs::path& backupDir,
                         const std::string& timestamp) {
    BackupResult result;
    if (sources.empty()) {
        result.error = "no files to back up";
        return result;
    }
    std::error_code ec;
    for (const auto& source : sources) {
        if (!fs::is_regular_file(source, ec) || ec) {
            result.error = "source file not found: " + source.string();
            return result;
        }
    }
    fs::create_directories(backupDir, ec);
    if (ec) {
        result.error = "cannot create backup directory: " + ec.message();
        return result;
    }
    for (const auto& source : sources) {
        const std::string base = source.filename().string() + "." + timestamp;
        fs::path target = backupDir / (base + ".bak");
        for (int n = 1; fs::exists(target, ec) && n < 1000; ++n) {
            target = backupDir / (base + "-" + std::to_string(n) + ".bak");
        }
        if (fs::exists(target, ec)) {
            result.error = "cannot pick a free backup name for " + source.string();
            return result;
        }
        fs::copy_file(source, target, fs::copy_options::none, ec);
        if (ec) {
            result.error = "copy failed for " + source.string() + ": " + ec.message();
            return result;
        }
        if (!SameContent(source, target)) {
            fs::remove(target, ec);
            result.error = "backup verification failed for " + source.string();
            return result;
        }
        result.files.push_back(target);
    }
    return result;
}

}  // namespace adl::settings