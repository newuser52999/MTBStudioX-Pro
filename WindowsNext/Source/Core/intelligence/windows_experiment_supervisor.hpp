#pragma once
// Bounded supervisor for a launched AppContainer + Job Object experiment.
// Provides wall-clock timeout, whole-job cancellation and resource accounting.
// stdout/stderr capture is deliberately not claimed: launcher pipe plumbing is a
// separate required integration before output-based benchmark ingestion.
#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>

#include "windows_appcontainer_process_launcher.hpp"

#include <cstdint>
#include <limits>
#include <string>

namespace mtb::ai::v2::experiment::windows {

enum class SupervisedRunStatus : std::uint8_t {
    Succeeded, Failed, TimedOut, WaitError, TerminationError, AccountingError
};

struct SupervisedRunReport {
    SupervisedRunStatus status = SupervisedRunStatus::WaitError;
    DWORD exit_code = STILL_ACTIVE;
    DWORD win32_error = ERROR_SUCCESS;
    std::uint64_t elapsed_milliseconds = 0;
    std::uint64_t peak_job_memory_bytes = 0;
    std::uint64_t total_job_user_cpu_100ns = 0;
    std::uint32_t active_processes_at_sample = 0;
    bool process_tree_termination_requested = false;
    bool process_signalled = false;
    bool output_streams_drained_to_eof = false;
    bool output_capture_complete = false;
    bool descendant_processes_terminated = false;
    std::uint64_t stdout_bytes_observed = 0;
    std::uint64_t stderr_bytes_observed = 0;
    bool stdout_truncated = false;
    bool stderr_truncated = false;
    std::string stdout_sha256;
    std::string stderr_sha256;
    std::string output_capture_status = "Unavailable";
};

class WindowsExperimentSupervisor final {
public:
    static SupervisedRunReport wait_and_enforce_timeout(
        RunningExperiment& run, std::uint32_t wall_timeout_ms,
        std::uint32_t termination_grace_ms = 5000) noexcept {

        SupervisedRunReport report;
        if (!run.process || !run.job || wall_timeout_ms == 0 ||
            wall_timeout_ms >= static_cast<std::uint32_t>(INFINITE)) {
            report.status = SupervisedRunStatus::WaitError;
            report.win32_error = ERROR_INVALID_PARAMETER;
            return report;
        }

        const ULONGLONG start = GetTickCount64();
        const DWORD waited = WaitForSingleObject(run.process.get(), wall_timeout_ms);
        report.elapsed_milliseconds = static_cast<std::uint64_t>(GetTickCount64() - start);

        if (waited == WAIT_TIMEOUT) {
            report.status = SupervisedRunStatus::TimedOut;
            report.process_tree_termination_requested = true;
            const auto terminated = run.cancel(ERROR_TIMEOUT);
            if (!terminated.success) {
                report.status = SupervisedRunStatus::TerminationError;
                report.win32_error = terminated.win32_error;
                return report;
            }
            const DWORD after_termination =
                WaitForSingleObject(run.process.get(), termination_grace_ms);
            report.elapsed_milliseconds = static_cast<std::uint64_t>(GetTickCount64() - start);
            report.process_signalled = after_termination == WAIT_OBJECT_0;
            if (!report.process_signalled) {
                report.status = SupervisedRunStatus::TerminationError;
                report.win32_error = after_termination == WAIT_FAILED
                    ? GetLastError() : WAIT_TIMEOUT;
                return report;
            }
            report.win32_error = ERROR_TIMEOUT;
        } else if (waited == WAIT_FAILED) {
            report.status = SupervisedRunStatus::WaitError;
            report.win32_error = GetLastError();
            return report;
        } else if (waited != WAIT_OBJECT_0) {
            report.status = SupervisedRunStatus::WaitError;
            report.win32_error = ERROR_INVALID_DATA;
            return report;
        } else {
            report.process_signalled = true;
            report.win32_error = ERROR_SUCCESS;
        }

        if (!GetExitCodeProcess(run.process.get(), &report.exit_code)) {
            report.status = SupervisedRunStatus::AccountingError;
            report.win32_error = GetLastError();
            return report;
        }

        // A primary process may leave descendants holding inherited pipe writers.
        // Stop any remaining job members before joining the output readers so EOF
        // is guaranteed and a child cannot outlive its experiment record.
        JOBOBJECT_BASIC_ACCOUNTING_INFORMATION pre_output_accounting{};
        if (!QueryInformationJobObject(run.job.get(), JobObjectBasicAccountingInformation,
                &pre_output_accounting, sizeof(pre_output_accounting), nullptr)) {
            report.status = SupervisedRunStatus::AccountingError;
            report.win32_error = GetLastError();
            return report;
        }
        if (pre_output_accounting.ActiveProcesses > 0) {
            const auto terminated_descendants = run.cancel(ERROR_PROCESS_ABORTED);
            if (!terminated_descendants.success) {
                report.status = SupervisedRunStatus::TerminationError;
                report.win32_error = terminated_descendants.win32_error;
                return report;
            }
            report.descendant_processes_terminated = true;
        }
        if (run.output) {
            run.output->join();
            const auto& out = run.output->stdout_evidence();
            const auto& err = run.output->stderr_evidence();
            report.stdout_bytes_observed = out.bytes_observed;
            report.stderr_bytes_observed = err.bytes_observed;
            report.stdout_truncated = out.truncated;
            report.stderr_truncated = err.truncated;
            report.stdout_sha256 = out.sha256_captured_bytes;
            report.stderr_sha256 = err.sha256_captured_bytes;
            report.output_streams_drained_to_eof = run.output->drained_to_eof();
            report.output_capture_complete = run.output->complete();
            if (report.output_capture_complete) {
                report.output_capture_status =
                    "Complete; all stream bytes retained and SHA-256 digests cover complete streams.";
            } else if (report.output_streams_drained_to_eof) {
                report.output_capture_status =
                    "Drained to EOF but truncated; SHA-256 digests cover captured bytes only.";
            } else {
                report.output_capture_status =
                    "Incomplete; inspect per-stream drain errors and finalisation status.";
            }
        } else {
            report.output_capture_status = "Unavailable; no output drain session attached.";
        }

        JOBOBJECT_EXTENDED_LIMIT_INFORMATION extended{};
        if (!QueryInformationJobObject(run.job.get(), JobObjectExtendedLimitInformation,
                &extended, sizeof(extended), nullptr)) {
            report.status = SupervisedRunStatus::AccountingError;
            report.win32_error = GetLastError();
            return report;
        }
        report.peak_job_memory_bytes =
            static_cast<std::uint64_t>(extended.PeakJobMemoryUsed);

        JOBOBJECT_BASIC_ACCOUNTING_INFORMATION basic{};
        if (!QueryInformationJobObject(run.job.get(), JobObjectBasicAccountingInformation,
                &basic, sizeof(basic), nullptr)) {
            report.status = SupervisedRunStatus::AccountingError;
            report.win32_error = GetLastError();
            return report;
        }
        report.total_job_user_cpu_100ns =
            basic.TotalUserTime.QuadPart < 0 ? 0u :
            static_cast<std::uint64_t>(basic.TotalUserTime.QuadPart);
        report.active_processes_at_sample = basic.ActiveProcesses;

        if (report.status != SupervisedRunStatus::TimedOut) {
            report.status = report.exit_code == 0
                ? SupervisedRunStatus::Succeeded : SupervisedRunStatus::Failed;
        }
        return report;
    }
};

} // namespace mtb::ai::v2::experiment::windows
#endif // _WIN32
