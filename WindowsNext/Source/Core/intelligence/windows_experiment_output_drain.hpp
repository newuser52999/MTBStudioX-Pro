#pragma once
// Concurrent stdout/stderr draining into bounded SHA-256 evidence collectors.
// Caller must close its copies of child write handles immediately after launch;
// otherwise EOF cannot be observed. Keep this session alive through process exit.
#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>

#include "windows_experiment_output_evidence.hpp"
#include "windows_experiment_stdio_pipes.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <thread>
#include <utility>

namespace mtb::ai::v2::experiment::windows {

struct PipeDrainResult {
    DWORD win32_error = ERROR_SUCCESS;
    bool reached_eof = false;
    bool evidence_error = false;
    std::uint64_t bytes_read = 0;
};

class ExperimentOutputDrain final {
public:
    explicit ExperimentOutputDrain(std::size_t max_stdout_bytes,
                                   std::size_t max_stderr_bytes)
        : stdout_evidence_(max_stdout_bytes), stderr_evidence_(max_stderr_bytes) {}

    ExperimentOutputDrain(const ExperimentOutputDrain&) = delete;
    ExperimentOutputDrain& operator=(const ExperimentOutputDrain&) = delete;
    ~ExperimentOutputDrain() { join(); }

    DWORD start(ChildStandardPipes&& pipes) {
        if (started_ || joined_) return ERROR_INVALID_STATE;
        if (!pipes.stdout_pipe.parent_read || !pipes.stderr_pipe.parent_read)
            return ERROR_INVALID_HANDLE;
        const NTSTATUS out_status = stdout_evidence_.initialize();
        if (out_status < 0) return ERROR_INVALID_DATA;
        const NTSTATUS err_status = stderr_evidence_.initialize();
        if (err_status < 0) return ERROR_INVALID_DATA;

        stdout_read_ = std::move(pipes.stdout_pipe.parent_read);
        stderr_read_ = std::move(pipes.stderr_pipe.parent_read);
        // Parent must not retain child write ends or NUL stdin after CreateProcess.
        pipes.stdout_pipe.child_write.reset();
        pipes.stderr_pipe.child_write.reset();
        pipes.stdin_null.reset();

        try {
            stdout_thread_ = std::thread(&ExperimentOutputDrain::drain,
                                         this, stdout_read_.get(),
                                         &stdout_evidence_, &stdout_result_);
            stderr_thread_ = std::thread(&ExperimentOutputDrain::drain,
                                         this, stderr_read_.get(),
                                         &stderr_evidence_, &stderr_result_);
        } catch (...) {
            // Closing read handles wakes a blocked ReadFile where supported;
            // if a thread was created, join it before returning.
            if (stdout_thread_.joinable()) {
                CancelSynchronousIo(stdout_thread_.native_handle());
                stdout_thread_.join();
            }
            if (stderr_thread_.joinable()) {
                CancelSynchronousIo(stderr_thread_.native_handle());
                stderr_thread_.join();
            }
            stdout_read_.reset();
            stderr_read_.reset();
            joined_ = true;
            return ERROR_NOT_ENOUGH_MEMORY;
        }
        started_ = true;
        return ERROR_SUCCESS;
    }

    void join() noexcept {
        if (joined_) return;
        if (stdout_thread_.joinable()) stdout_thread_.join();
        if (stderr_thread_.joinable()) stderr_thread_.join();
        if (started_) {
            stdout_finalize_status_ = stdout_evidence_.finalize();
            stderr_finalize_status_ = stderr_evidence_.finalize();
        }
        joined_ = true;
    }

    const LogEvidence& stdout_evidence() const noexcept { return stdout_evidence_.evidence(); }
    const LogEvidence& stderr_evidence() const noexcept { return stderr_evidence_.evidence(); }
    const PipeDrainResult& stdout_result() const noexcept { return stdout_result_; }
    const PipeDrainResult& stderr_result() const noexcept { return stderr_result_; }
    NTSTATUS stdout_finalize_status() const noexcept { return stdout_finalize_status_; }
    NTSTATUS stderr_finalize_status() const noexcept { return stderr_finalize_status_; }
    bool drained_to_eof() const noexcept {
        return joined_ && started_ && stdout_result_.reached_eof &&
            stderr_result_.reached_eof && stdout_finalize_status_ >= 0 &&
            stderr_finalize_status_ >= 0 && !stdout_result_.evidence_error &&
            !stderr_result_.evidence_error;
    }

    // "Complete" means the entire stream was retained, not merely drained.
    bool complete() const noexcept {
        return drained_to_eof() && !stdout_evidence_.evidence().truncated &&
            !stderr_evidence_.evidence().truncated;
    }

private:
    static void drain(HANDLE pipe, BoundedLogEvidenceCollector* collector,
                      PipeDrainResult* result) noexcept {
        std::array<char, 16 * 1024> buffer{};
        for (;;) {
            DWORD bytes = 0;
            if (!ReadFile(pipe, buffer.data(), static_cast<DWORD>(buffer.size()),
                          &bytes, nullptr)) {
                const DWORD error = GetLastError();
                if (error == ERROR_BROKEN_PIPE) {
                    result->reached_eof = true;
                    break;
                }
                result->win32_error = error;
                break;
            }
            if (bytes == 0) {
                result->reached_eof = true;
                break;
            }
            if (bytes > (std::numeric_limits<std::uint64_t>::max)() -
                            result->bytes_read) {
                result->evidence_error = true;
            } else {
                result->bytes_read += bytes;
            }
            // Once the storage cap is reached, append() still counts observed
            // bytes and marks truncation. Always continue draining to avoid deadlock.
            if (collector->append(buffer.data(), bytes) < 0)
                result->evidence_error = true;
        }
    }

    UniqueHandle stdout_read_;
    UniqueHandle stderr_read_;
    BoundedLogEvidenceCollector stdout_evidence_;
    BoundedLogEvidenceCollector stderr_evidence_;
    PipeDrainResult stdout_result_{};
    PipeDrainResult stderr_result_{};
    std::thread stdout_thread_;
    std::thread stderr_thread_;
    NTSTATUS stdout_finalize_status_ = 0;
    NTSTATUS stderr_finalize_status_ = 0;
    bool started_ = false;
    bool joined_ = false;
};

} // namespace mtb::ai::v2::experiment::windows
#endif // _WIN32
