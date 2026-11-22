#include "core/ProcessLauncher.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <tlhelp32.h>
#include <wchar.h>

#include <optional>

namespace adl::core {
namespace {

// Дублирует вспомогательный код из ProcessRunner.cpp; общий модуль вынесем при рефакторинге.
std::optional<std::wstring> Utf8ToWide(const std::string& s) {
    if (s.empty()) {
        return std::wstring{};
    }
    const int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s.data(),
                                      static_cast<int>(s.size()), nullptr, 0);
    if (n <= 0) {
        return std::nullopt;
    }
    std::wstring w(static_cast<std::size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s.data(), static_cast<int>(s.size()),
                        w.data(), n);
    return w;
}

std::wstring QuoteArg(const std::wstring& arg) {
    if (!arg.empty() && arg.find_first_of(L" \t\n\v\"") == std::wstring::npos) {
        return arg;
    }
    std::wstring out = L"\"";
    std::size_t i = 0;
    while (i < arg.size()) {
        std::size_t backslashes = 0;
        while (i < arg.size() && arg[i] == L'\\') {
            ++i;
            ++backslashes;
        }
        if (i == arg.size()) {
            out.append(backslashes * 2, L'\\');
            break;
        }
        if (arg[i] == L'"') {
            out.append(backslashes * 2 + 1, L'\\');
            out.push_back(L'"');
        } else {
            out.append(backslashes, L'\\');
            out.push_back(arg[i]);
        }
        ++i;
    }
    out.push_back(L'"');
    return out;
}

LaunchResult Fail(std::string message) {
    LaunchResult r;
    r.error = std::move(message);
    return r;
}

}  // namespace

LaunchResult StartDetached(const std::filesystem::path& executable,
                           const std::vector<std::string>& args,
                           const std::filesystem::path& workingDirectory) {
    if (executable.empty()) {
        return Fail("executable path is empty");
    }
    std::wstring commandLine = QuoteArg(executable.wstring());
    for (const auto& a : args) {
        if (a.find('\0') != std::string::npos) {
            return Fail("argument contains a NUL character");
        }
        const auto wide = Utf8ToWide(a);
        if (!wide) {
            return Fail("argument is not valid UTF-8");
        }
        commandLine.push_back(L' ');
        commandLine += QuoteArg(*wide);
    }
    if (commandLine.size() >= 32767) {
        return Fail("command line is too long");
    }

    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    const std::wstring cwd = workingDirectory.wstring();
    const BOOL ok = CreateProcessW(executable.c_str(), commandLine.data(), nullptr, nullptr, FALSE,
                                   DETACHED_PROCESS | CREATE_NEW_PROCESS_GROUP, nullptr,
                                   cwd.empty() ? nullptr : cwd.c_str(), &si, &pi);
    if (!ok) {
        return Fail("CreateProcessW failed (Windows error " + std::to_string(GetLastError()) + ")");
    }
    LaunchResult result;
    result.ok = true;
    result.pid = pi.dwProcessId;
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return result;
}

std::vector<std::uint32_t> FindProcessIds(const std::wstring& exeName) {
    std::vector<std::uint32_t> pids;
    const HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snapshot == INVALID_HANDLE_VALUE) {
        return pids;
    }
    PROCESSENTRY32W entry{};
    entry.dwSize = sizeof(entry);
    if (Process32FirstW(snapshot, &entry)) {
        do {
            if (_wcsicmp(entry.szExeFile, exeName.c_str()) == 0) {
                pids.push_back(entry.th32ProcessID);
            }
        } while (Process32NextW(snapshot, &entry));
    }
    CloseHandle(snapshot);
    return pids;
}

}  // namespace adl::core