#include "../../Source/Core/intelligence/windows_experiment_supervisor.hpp"

#if defined(_WIN32)
#include <iostream>

using namespace mtb::ai::v2::experiment::windows;

int main() {
    RunningExperiment empty;
    auto invalid = WindowsExperimentSupervisor::wait_and_enforce_timeout(empty, 1000);
    if (invalid.status != SupervisedRunStatus::WaitError ||
        invalid.win32_error != ERROR_INVALID_PARAMETER) return 1;

    auto zero_timeout = WindowsExperimentSupervisor::wait_and_enforce_timeout(empty, 0);
    if (zero_timeout.status != SupervisedRunStatus::WaitError ||
        zero_timeout.win32_error != ERROR_INVALID_PARAMETER) return 2;

    auto infinite_timeout = WindowsExperimentSupervisor::wait_and_enforce_timeout(
        empty, static_cast<std::uint32_t>(INFINITE));
    if (infinite_timeout.status != SupervisedRunStatus::WaitError ||
        infinite_timeout.win32_error != ERROR_INVALID_PARAMETER) return 3;

    // This contract test intentionally does not launch a process. End-to-end
    // timeout, Job Object accounting and cancellation require Windows runtime CI.
    if (invalid.output_capture_status.find("Not implemented") == std::string::npos)
        return 4;

    std::cout << "Windows experiment supervisor validation tests passed.\n";
    return 0;
}
#else
int main() { return 0; }
#endif
