#pragma once
// Windows Job Object resource containment primitives for MTB AI experiments.
// This is NOT a complete sandbox: filesystem ACLs, token isolation and network
// isolation must be provided by a separate platform security layer.
#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>

#include <cstdint>
#include <limits>
#include <string>

namespace mtb::ai::v2::experiment::windows {

class UniqueHandle final {
public:
    UniqueHandle() noexcept = default;
    explicit UniqueHandle(HANDLE handle) noexcept : handle_(handle) {}
    ~UniqueHandle() { reset(); }
    UniqueHandle(const UniqueHandle&) = delete;
    UniqueHandle& operator=(const UniqueHandle&) = delete;
    UniqueHandle(UniqueHandle&& other) noexcept : handle_(other.release()) {}
    UniqueHandle& operator=(UniqueHandle&& other) noexcept {
        if (this != &other) reset(other.release());
        return *this;
    }
    HANDLE get() const noexcept { return handle_; }
    explicit operator bool() const noexcept {
        return handle_ != nullptr && handle_ != INVALID_HANDLE_VALUE;
    }
    HANDLE release() noexcept {
        HANDLE value = handle_;
        handle_ = nullptr;
        return value;
    }
    void reset(HANDLE value = nullptr) noexcept {
        if (*this) CloseHandle(handle_);
        handle_ = value;
    }
private:
    HANDLE handle_ = nullptr;
};

struct JobObjectResult {
    bool success = false;
    DWORD win32_error = ERROR_SUCCESS;
    std::wstring operation;
};

class JobObjectContainment final {
public:
    JobObjectContainment() = default;
    JobObjectContainment(const JobObjectContainment&) = delete;
    JobObjectContainment& operator=(const JobObjectContainment&) = delete;
    JobObjectContainment(JobObjectContainment&&) noexcept = default;
    JobObjectContainment& operator=(JobObjectContainment&&) noexcept = default;

    static JobObjectResult create(JobObjectContainment& out,
                                  std::uint32_t memory_megabytes,
                                  std::uint32_t max_processes,
                                  std::uint32_t cpu_milliseconds) {
        if (memory_megabytes < 64 || memory_megabytes > 32768 ||
            max_processes == 0 || max_processes > 8 ||
            cpu_milliseconds == 0 || cpu_milliseconds > 3600000) {
            return {false, ERROR_INVALID_PARAMETER, L"validate resource limits"};
        }

        HANDLE raw = CreateJobObjectW(nullptr, nullptr);
        if (raw == nullptr) return {false, GetLastError(), L"CreateJobObjectW"};
        UniqueHandle candidate(raw);

        JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
        limits.BasicLimitInformation.LimitFlags =
            JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE |
            JOB_OBJECT_LIMIT_ACTIVE_PROCESS |
            JOB_OBJECT_LIMIT_JOB_TIME |
            JOB_OBJECT_LIMIT_JOB_MEMORY;
        limits.BasicLimitInformation.ActiveProcessLimit = max_processes;
        // Job time is expressed in 100-nanosecond units.
        limits.BasicLimitInformation.PerJobUserTimeLimit.QuadPart =
            static_cast<LONGLONG>(cpu_milliseconds) * 10000LL;
        const std::uint64_t memory_bytes =
            static_cast<std::uint64_t>(memory_megabytes) * 1024ULL * 1024ULL;
        if (memory_bytes > static_cast<std::uint64_t>(
                (std::numeric_limits<SIZE_T>::max)())) {
            return {false, ERROR_ARITHMETIC_OVERFLOW, L"convert memory limit"};
        }
        limits.JobMemoryLimit = static_cast<SIZE_T>(memory_bytes);
        limits.BasicLimitInformation.LimitFlags |= JOB_OBJECT_LIMIT_JOB_MEMORY;

        if (!SetInformationJobObject(raw, JobObjectExtendedLimitInformation,
                &limits, sizeof(limits))) {
            return {false, GetLastError(), L"SetInformationJobObject"};
        }
        out.handle_ = std::move(candidate);
        return {true, ERROR_SUCCESS, L"configured job object"};
    }

    JobObjectResult assign_suspended_process(HANDLE process) const {
        if (!handle_ || process == nullptr || process == INVALID_HANDLE_VALUE)
            return {false, ERROR_INVALID_HANDLE, L"validate handles"};
        if (!AssignProcessToJobObject(handle_.get(), process))
            return {false, GetLastError(), L"AssignProcessToJobObject"};
        return {true, ERROR_SUCCESS, L"assigned process to job"};
    }

    JobObjectResult terminate(UINT exit_code) const {
        if (!handle_) return {false, ERROR_INVALID_HANDLE, L"validate job handle"};
        if (!TerminateJobObject(handle_.get(), exit_code))
            return {false, GetLastError(), L"TerminateJobObject"};
        return {true, ERROR_SUCCESS, L"terminated job process tree"};
    }

    HANDLE get() const noexcept { return handle_.get(); }
    explicit operator bool() const noexcept { return static_cast<bool>(handle_); }

private:
    UniqueHandle handle_;
};

} // namespace mtb::ai::v2::experiment::windows
#endif // _WIN32
