#pragma once
// Safe anonymous-pipe primitives for future AppContainer stdout/stderr capture.
// Parent read handles are non-inheritable; only child write handles are inheritable.
// A caller must continuously drain both read handles concurrently.
#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#include "windows_job_object_containment.hpp"

namespace mtb::ai::v2::experiment::windows {

struct ChildOutputPipe {
    UniqueHandle parent_read;
    UniqueHandle child_write;
};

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
    startup.StartupInfo.hStdInput = child_stdin != nullptr
        ? child_stdin : GetStdHandle(STD_INPUT_HANDLE);
    return ERROR_SUCCESS;
}

} // namespace mtb::ai::v2::experiment::windows
#endif // _WIN32
