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
    std::string output_capture_status = "Not implemented: stdout/stderr pipes are not connected.";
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
