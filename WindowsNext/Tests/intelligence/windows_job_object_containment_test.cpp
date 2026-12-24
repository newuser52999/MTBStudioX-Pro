#include "../../Source/Core/intelligence/windows_job_object_containment.hpp"

#if defined(_WIN32)
#include <iostream>

using namespace mtb::ai::v2::experiment::windows;

int main() {
    JobObjectContainment job;
    const auto created = JobObjectContainment::create(job, 1024, 2, 300000);
    if (!created.success || !job) return 1;
    if (created.win32_error != ERROR_SUCCESS) return 2;
    if (job.get() == nullptr) return 3;

    JobObjectContainment invalid;
    const auto bad_memory = JobObjectContainment::create(invalid, 0, 1, 1000);
    if (bad_memory.success || bad_memory.win32_error != ERROR_INVALID_PARAMETER) return 4;

    const auto bad_processes = JobObjectContainment::create(invalid, 1024, 0, 1000);
    if (bad_processes.success || bad_processes.win32_error != ERROR_INVALID_PARAMETER) return 5;

    const auto bad_cpu = JobObjectContainment::create(invalid, 1024, 1, 0);
    if (bad_cpu.success || bad_cpu.win32_error != ERROR_INVALID_PARAMETER) return 6;

    // A null process handle must be rejected before calling AssignProcessToJobObject.
    const auto bad_assign = job.assign_suspended_process(nullptr);
    if (bad_assign.success || bad_assign.win32_error != ERROR_INVALID_HANDLE) return 7;

    // Destruction closes the job handle; JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE
    // is configured so any assigned process tree is terminated on cleanup.
    std::cout << "Windows Job Object containment tests passed.\n";
    return 0;
}
#else
int main() { return 0; }
#endif
