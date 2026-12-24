#pragma once
// Safe anonymous-pipe primitives for future AppContainer stdout/stderr capture.
// Parent read handles are non-inheritable; only child write handles are inheritable.
// A caller must continuously drain both read handles concurrently.
#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#include <utility>
#include "windows_job_object_containment.hpp"

namespace mtb::ai::v2::experiment::windows {

struct ChildOutputPipe {
    UniqueHandle parent_read;
    UniqueHandle child_write;
};

inline DWORD create_child_output_pipe(ChildOutputPipe& out) noexcept;

struct ChildStandardPipes {
    ChildOutputPipe stdout_pipe;
    ChildOutputPipe stderr_pipe;
    UniqueHandle stdin_null;
};

inline DWORD create_child_standard_pipes(ChildStandardPipes& out) noexcept {
    ChildStandardPipes candidate;
    DWORD error = create_child_output_pipe(candidate.stdout_pipe);
    if (error != ERROR_SUCCESS) return error;
    error = create_child_output_pipe(candidate.stderr_pipe);
    if (error != ERROR_SUCCESS) return error;
    SECURITY_ATTRIBUTES security{};
    security.nLength = sizeof(security);
    security.bInheritHandle = TRUE;
    HANDLE input = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
        &security, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (input == INVALID_HANDLE_VALUE) return GetLastError();
    candidate.stdin_null.reset(input);
    out = std::move(candidate);
    return ERROR_SUCCESS;
}

inline DWORD create_child_output_pipe(ChildOutputPipe& out) noexcept {
    SECURITY_ATTRIBUTES security{};
    security.nLength = sizeof(security);
    security.bInheritHandle = TRUE;
    HANDLE read_raw = nullptr;
    HANDLE write_raw = nullptr;
    if (!CreatePipe(&read_raw, &write_raw, &security, 0))
        return GetLastError();

    UniqueHandle read_handle(read_raw);
    UniqueHandle write_handle(write_raw);
    if (!SetHandleInformation(read_handle.get(), HANDLE_FLAG_INHERIT, 0))
        return GetLastError();

    out.parent_read = std::move(read_handle);
    out.child_write = std::move(write_handle);
    return ERROR_SUCCESS;
}

inline DWORD configure_child_handle_allowlist(
    STARTUPINFOEXW& startup, const ChildStandardPipes& pipes,
    HANDLE (&inherited)[3]) noexcept {
    if (startup.lpAttributeList == nullptr || !pipes.stdout_pipe.child_write ||
        !pipes.stderr_pipe.child_write || !pipes.stdin_null)
        return ERROR_INVALID_HANDLE;
    inherited[0] = pipes.stdout_pipe.child_write.get();
    inherited[1] = pipes.stderr_pipe.child_write.get();
    inherited[2] = pipes.stdin_null.get();
    // The caller-owned array must remain alive through CreateProcessW because
    // the attribute list retains the supplied value pointer.
    if (!UpdateProcThreadAttribute(startup.lpAttributeList, 0,
            PROC_THREAD_ATTRIBUTE_HANDLE_LIST, inherited, sizeof(inherited),
            nullptr, nullptr)) return GetLastError();
    return ERROR_SUCCESS;
}

inline DWORD configure_child_standard_output(
    STARTUPINFOEXW& startup,
    HANDLE child_stdout,
    HANDLE child_stderr,
    HANDLE child_stdin = nullptr) noexcept {

    if (child_stdout == nullptr || child_stderr == nullptr)
        return ERROR_INVALID_HANDLE;
    startup.StartupInfo.dwFlags |= STARTF_USESTDHANDLES;
    startup.StartupInfo.hStdOutput = child_stdout;
    startup.StartupInfo.hStdError = child_stderr;
    if (child_stdin == nullptr) return ERROR_INVALID_HANDLE;
    startup.StartupInfo.hStdInput = child_stdin;
    return ERROR_SUCCESS;
}

} // namespace mtb::ai::v2::experiment::windows
#endif // _WIN32
