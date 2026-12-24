#pragma once
// Windows process backend for MTB AI build jobs.
// Executes only validated BuildPlan jobs, using explicit absolute tool paths,
// CreateProcessW (never a shell), a kill-on-close Job Object, timeout enforcement,
// and bounded merged stdout/stderr capture. Windows-only by design.
#include "mtb_ai_build_plan.hpp"
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <filesystem>
#include <map>
#include <string>
#include <vector>

namespace mtb::ai::build {

struct WindowsToolPaths {
    std::map<Tool, std::wstring> absolute_paths;
};

struct WindowsRunOptions {
    std::wstring checkout_root;
    std::size_t max_capture_bytes = 4u * 1024u * 1024u;
};

inline std::wstring utf8_to_wide(const std::string& value) {
    if (value.empty()) return {};
    const int count = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS,
        value.data(), static_cast<int>(value.size()), nullptr, 0);
    if (count <= 0) return {};
    std::wstring out(static_cast<std::size_t>(count), L'\0');
    if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, value.data(),
        static_cast<int>(value.size()), &out[0], count) != count) return {};
    return out;
}

inline std::wstring quote_windows_argument(const std::wstring& arg) {
    std::wstring out = L"\"";
    std::size_t slashes = 0;
    for (wchar_t c : arg) {
        if (c == L'\\') { ++slashes; continue; }
        if (c == L'"') {
            out.append(slashes * 2 + 1, L'\\');
            out.push_back(L'"');
            slashes = 0;
            continue;
        }
        out.append(slashes, L'\\');
        slashes = 0;
        out.push_back(c);
    }
    out.append(slashes * 2, L'\\');
    out.push_back(L'"');
    return out;
}

inline bool path_is_within(const std::filesystem::path& root,
                           const std::filesystem::path& candidate) {
    auto r = root.begin();
    auto c = candidate.begin();
    for (; r != root.end(); ++r, ++c)
        if (c == candidate.end() || *r != *c) return false;
    return true;
}

class WindowsProcessRunner {
    const BuildPlan& plan_;
    WindowsToolPaths tools_;
    WindowsRunOptions options_;

    static void close_handle(HANDLE& h) {
        if (h && h != INVALID_HANDLE_VALUE) CloseHandle(h);
        h = nullptr;
    }

public:
    WindowsProcessRunner(const BuildPlan& plan, WindowsToolPaths tools,
                         WindowsRunOptions options)
        : plan_(plan), tools_(std::move(tools)), options_(std::move(options)) {}

    JobResult run(const BuildJob& job) const {
        JobResult result;
        result.job_id = job.job_id;
        result.source_revision = job.source_revision;
        result.state = JobState::Blocked;

        const auto planned = std::find_if(plan_.jobs().begin(), plan_.jobs().end(),
            [&](const BuildJob& item) { return item.job_id == job.job_id; });
        if (planned == plan_.jobs().end() ||
            planned->source_revision != job.source_revision ||
            planned->executable != job.executable ||
            planned->arguments != job.arguments) {
            result.log_excerpt = "Job does not match the validated build plan.";
            return result;
        }
        const auto tool = tools_.absolute_paths.find(job.tool);
        if (tool == tools_.absolute_paths.end() || tool->second.empty()) {
            result.log_excerpt = "No explicitly configured absolute path for tool.";
            return result;
        }
        const std::filesystem::path exe(tool->second);
        if (!exe.is_absolute() || exe.filename().wstring() != utf8_to_wide(job.executable)) {
            result.log_excerpt = "Configured tool path is not absolute or filename does not match allowlist.";
            return result;
        }

        std::error_code ec;
        const auto root = std::filesystem::weakly_canonical(options_.checkout_root, ec);
        if (ec || root.empty()) {
            result.log_excerpt = "Checkout root cannot be resolved.";
            return result;
        }
        const auto cwd = std::filesystem::weakly_canonical(
            root / std::filesystem::path(utf8_to_wide(job.working_directory)), ec);
        if (ec || !path_is_within(root, cwd) || !std::filesystem::is_directory(cwd, ec)) {
            result.log_excerpt = "Working directory is outside checkout or is not a directory.";
            return result;
        }
        const auto canonical_exe = std::filesystem::weakly_canonical(exe, ec);
        if (ec || !std::filesystem::is_regular_file(canonical_exe, ec)) {
            result.log_excerpt = "Configured compiler executable does not exist.";
            return result;
        }

        SECURITY_ATTRIBUTES sa{};
        sa.nLength = sizeof(sa);
        sa.bInheritHandle = TRUE;
        HANDLE read_pipe = nullptr, write_pipe = nullptr;
        if (!CreatePipe(&read_pipe, &write_pipe, &sa, 0)) {
            result.log_excerpt = "CreatePipe failed.";
            return result;
        }
        SetHandleInformation(read_pipe, HANDLE_FLAG_INHERIT, 0);

        std::wstring command = quote_windows_argument(canonical_exe.wstring());
        for (const auto& arg : job.arguments) {
            const auto wide = utf8_to_wide(arg);
            if (wide.empty()) {
                close_handle(read_pipe); close_handle(write_pipe);
                result.log_excerpt = "Argument is not valid UTF-8.";
                return result;
            }
            command.push_back(L' ');
            command += quote_windows_argument(wide);
        }
        std::vector<wchar_t> mutable_command(command.begin(), command.end());
        mutable_command.push_back(L'\0');

        STARTUPINFOW si{};
        si.cb = sizeof(si);
        si.dwFlags = STARTF_USESTDHANDLES;
        si.hStdOutput = write_pipe;
        si.hStdError = write_pipe;
        si.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
        PROCESS_INFORMATION pi{};
        const DWORD flags = CREATE_NO_WINDOW | CREATE_SUSPENDED | CREATE_UNICODE_ENVIRONMENT;
        const BOOL created = CreateProcessW(canonical_exe.c_str(), mutable_command.data(),
            nullptr, nullptr, TRUE, flags, nullptr, cwd.c_str(), &si, &pi);
        close_handle(write_pipe);
        if (!created) {
            close_handle(read_pipe);
            result.log_excerpt = "CreateProcessW failed; check configured tool and permissions.";
            return result;
        }

        HANDLE job_handle = CreateJobObjectW(nullptr, nullptr);
        bool assigned = false;
        if (job_handle) {
            JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
            limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
            SetInformationJobObject(job_handle, JobObjectExtendedLimitInformation,
                &limits, sizeof(limits));
            assigned = AssignProcessToJobObject(job_handle, pi.hProcess) != FALSE;
        }
        if (!assigned) {
            TerminateProcess(pi.hProcess, 125);
            ResumeThread(pi.hThread);
            WaitForSingleObject(pi.hProcess, 5000);
            close_handle(pi.hThread); close_handle(pi.hProcess);
            close_handle(job_handle); close_handle(read_pipe);
            result.log_excerpt = "Could not place process in kill-on-close Job Object; execution blocked.";
            return result;
        }
        ResumeThread(pi.hThread);
        close_handle(pi.hThread);
        result.state = JobState::Running;

        const std::size_t cap = std::min(job.max_log_bytes, options_.max_capture_bytes);
        const ULONGLONG start = GetTickCount64();
        const ULONGLONG timeout_ms = static_cast<ULONGLONG>(job.timeout_seconds) * 1000u;
        bool exited = false;
        while (!exited) {
            DWORD available = 0;
            if (PeekNamedPipe(read_pipe, nullptr, 0, nullptr, &available, nullptr) && available) {
                char buffer[4096];
                DWORD read = 0;
                const DWORD request = static_cast<DWORD>(
                    std::min<std::size_t>(sizeof(buffer), available));
                if (ReadFile(read_pipe, buffer, request, &read, nullptr) && read) {
                    const auto room = cap > result.log_excerpt.size()
                        ? cap - result.log_excerpt.size() : 0;
                    result.log_excerpt.append(buffer, std::min<std::size_t>(read, room));
                }
            }
            const DWORD wait = WaitForSingleObject(pi.hProcess, 10);
            if (wait == WAIT_OBJECT_0) { exited = true; break; }
            if (wait == WAIT_FAILED) break;
            if (GetTickCount64() - start >= timeout_ms) {
                result.timed_out = true;
                TerminateJobObject(job_handle, 124);
                WaitForSingleObject(pi.hProcess, 5000);
                exited = true;
                break;
            }
        }

        DWORD exit_code = 125;
        if (GetExitCodeProcess(pi.hProcess, &exit_code)) result.exit_code = static_cast<int>(exit_code);
        else result.exit_code = 125;
        // Drain any bytes already buffered, still respecting the configured cap.
        for (;;) {
            DWORD available = 0, read = 0;
            char buffer[4096];
            if (!PeekNamedPipe(read_pipe, nullptr, 0, nullptr, &available, nullptr) || !available)
                break;
            const DWORD request = static_cast<DWORD>(std::min<std::size_t>(sizeof(buffer), available));
            if (!ReadFile(read_pipe, buffer, request, &read, nullptr) || !read) break;
            const auto room = cap > result.log_excerpt.size() ? cap - result.log_excerpt.size() : 0;
            result.log_excerpt.append(buffer, std::min<std::size_t>(read, room));
        }
        result.state = result.timed_out ? JobState::TimedOut :
            (result.exit_code == 0 ? JobState::Passed : JobState::Failed);
        close_handle(read_pipe);
        close_handle(pi.hProcess);
        close_handle(job_handle);
        return result;
    }
};

} // namespace mtb::ai::build
#endif // _WIN32
