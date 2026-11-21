#include "core/ProcessRunner.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <optional>
#include <utility>

namespace adl::core {
namespace {

class Handle {
public:
    Handle() = default;
    explicit Handle(HANDLE h) : m_h(h) {}
    Handle(const Handle&) = delete;
    Handle& operator=(const Handle&) = delete;
    Handle(Handle&& o) noexcept : m_h(std::exchange(o.m_h, nullptr)) {}
    Handle& operator=(Handle&& o) noexcept {
        if (this != &o) {
            Reset();
            m_h = std::exchange(o.m_h, nullptr);
        }
        return *this;
    }
    ~Handle() { Reset(); }

    HANDLE Get() const { return m_h; }
    HANDLE* Put() {
        Reset();
        return &m_h;
    }
    void Reset() {
        if (m_h && m_h != INVALID_HANDLE_VALUE) {
            CloseHandle(m_h);
        }
        m_h = nullptr;
    }

private:
    HANDLE m_h = nullptr;
};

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

// Квотирование по правилам CommandLineToArgvW / MSVCRT.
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

bool MakePipe(Handle& readEnd, Handle& writeEnd) {
    SECURITY_ATTRIBUTES sa{};
    sa.nLength = sizeof(sa);
    sa.bInheritHandle = TRUE;
    if (!CreatePipe(readEnd.Put(), writeEnd.Put(), &sa, 0)) {
        return false;
    }
    // Читающий конец не должен наследоваться дочерним процессом.
    return SetHandleInformation(readEnd.Get(), HANDLE_FLAG_INHERIT, 0) != 0;
}

// Забирает уже доступные данные, не блокируясь. Лишнее сверх лимита отбрасывается.
void Drain(HANDLE pipe, std::string& sink, std::size_t cap, bool& truncated) {
    char buf[4096];
    for (;;) {
        DWORD avail = 0;
        if (!PeekNamedPipe(pipe, nullptr, 0, nullptr, &avail, nullptr) || avail == 0) {
            return;
        }
        DWORD got = 0;
        const DWORD toRead = std::min<DWORD>(avail, static_cast<DWORD>(sizeof(buf)));
        if (!ReadFile(pipe, buf, toRead, &got, nullptr) || got == 0) {
            return;
        }
        if (sink.size() < cap) {
            const std::size_t room = cap - sink.size();
            const std::size_t take = std::min<std::size_t>(got, room);
            sink.append(buf, take);
            if (take < got) {
                truncated = true;
            }
        } else {
            truncated = true;
        }
    }
}

ProcessResult Fail(ProcessError error, std::string message) {
    ProcessResult r;
    r.error = error;
    r.message = std::move(message);
    return r;
}

}  // namespace

ProcessResult RunProcess(const std::filesystem::path& executable,
                         const std::vector<std::string>& args,
                         const ProcessOptions& options) {
    if (executable.empty()) {
        return Fail(ProcessError::InvalidArgument, "executable path is empty");
    }
    if (options.timeout <= std::chrono::milliseconds::zero()) {
        return Fail(ProcessError::InvalidArgument, "timeout must be positive");
    }

    std::wstring commandLine = QuoteArg(executable.wstring());
    for (const auto& a : args) {
        if (a.find('\0') != std::string::npos) {
            return Fail(ProcessError::InvalidArgument, "argument contains a NUL character");
        }
        const auto wide = Utf8ToWide(a);
        if (!wide) {
            return Fail(ProcessError::InvalidArgument, "argument is not valid UTF-8");
        }
        commandLine.push_back(L' ');
        commandLine += QuoteArg(*wide);
    }
    if (commandLine.size() >= 32767) {
        return Fail(ProcessError::InvalidArgument, "command line is too long");
    }

    Handle outRead, outWrite, errRead, errWrite;
    if (!MakePipe(outRead, outWrite) || !MakePipe(errRead, errWrite)) {
        return Fail(ProcessError::IoError, "failed to create pipes");
    }

    // stdin = NUL, чтобы процесс не ждал ввода.
    SECURITY_ATTRIBUTES sa{};
    sa.nLength = sizeof(sa);
    sa.bInheritHandle = TRUE;
    Handle nul(CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa,
                           OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr));
    if (nul.Get() == nullptr) {
        return Fail(ProcessError::IoError, "failed to open NUL device");
    }

    STARTUPINFOW si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdInput = nul.Get();
    si.hStdOutput = outWrite.Get();
    si.hStdError = errWrite.Get();

    PROCESS_INFORMATION pi{};
    const std::wstring cwd = options.workingDirectory.wstring();
    const BOOL started = CreateProcessW(
        executable.c_str(), commandLine.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW,
        nullptr, cwd.empty() ? nullptr : cwd.c_str(), &si, &pi);
    if (!started) {
        return Fail(ProcessError::StartFailed,
                    "CreateProcessW failed (Windows error " + std::to_string(GetLastError()) + ")");
    }
    Handle process(pi.hProcess);
    Handle thread(pi.hThread);

    // Родителю концы записи больше не нужны.
    outWrite.Reset();
    errWrite.Reset();
    nul.Reset();

    ProcessResult result;
    const auto deadline = std::chrono::steady_clock::now() + options.timeout;
    bool timedOut = false;
    bool waitFailed = false;

    for (;;) {
        Drain(outRead.Get(), result.stdoutText, options.maxOutputBytes, result.outputTruncated);
        Drain(errRead.Get(), result.stderrText, options.maxOutputBytes, result.outputTruncated);

        const DWORD w = WaitForSingleObject(process.Get(), 20);
        if (w == WAIT_OBJECT_0) {
            break;
        }
        if (w != WAIT_TIMEOUT) {
            waitFailed = true;
            break;
        }
        if (std::chrono::steady_clock::now() >= deadline) {
            TerminateProcess(process.Get(), 1);
            WaitForSingleObject(process.Get(), 2000);
            timedOut = true;
            break;
        }
    }

    // Финальное вычитывание того, что осталось в буферах каналов.
    Drain(outRead.Get(), result.stdoutText, options.maxOutputBytes, result.outputTruncated);
    Drain(errRead.Get(), result.stderrText, options.maxOutputBytes, result.outputTruncated);

    if (timedOut) {
        result.error = ProcessError::Timeout;
        result.message = "process did not finish within " +
                         std::to_string(options.timeout.count()) + " ms and was terminated";
        return result;
    }
    if (waitFailed) {
        result.error = ProcessError::IoError;
        result.message = "waiting for the process failed";
        return result;
    }

    DWORD code = 0;
    if (!GetExitCodeProcess(process.Get(), &code)) {
        result.error = ProcessError::IoError;
        result.message = "failed to read the process exit code";
        return result;
    }
    result.exitCode = code;
    if (code != 0) {
        result.message = "process exited with code " + std::to_string(code);
    }
    return result;
}

}  // namespace adl::core