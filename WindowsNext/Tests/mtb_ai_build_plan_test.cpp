#include "../Source/Core/mtb_ai_build_plan.hpp"

int main() {
    using namespace mtb::ai::build;
    BuildPlan plan;
    BuildJob configure;
    configure.job_id = "configure";
    configure.tool = Tool::CMake;
    configure.stage = Stage::Configure;
    configure.executable = "cmake";
    configure.arguments = {"-S", ".", "-B", "build"};
    configure.working_directory = "WindowsNext";
    configure.source_revision = "rev-abc";
    configure.timeout_seconds = 300;
    configure.max_log_bytes = 65536;
    if (!plan.add(configure)) return 1;

    BuildJob compile;
    compile.job_id = "compile";
    compile.tool = Tool::CMake;
    compile.stage = Stage::Compile;
    compile.executable = "cmake";
    compile.arguments = {"--build", "build", "--config", "Release"};
    compile.working_directory = "WindowsNext";
    compile.source_revision = "rev-abc";
    compile.timeout_seconds = 1800;
    compile.max_log_bytes = 1024 * 1024;
    compile.depends_on = {"configure"};
    if (!plan.add(compile)) return 2;

    JobResult passed;
    passed.job_id = "configure";
    passed.state = JobState::Passed;
    passed.exit_code = 0;
    passed.source_revision = "rev-abc";
    if (!plan.validate_result(passed) ||
        !plan.dependencies_passed("compile", {passed})) return 3;

    JobResult wrong_revision = passed;
    wrong_revision.source_revision = "rev-old";
    if (plan.validate_result(wrong_revision)) return 4;
    JobResult false_pass = passed;
    false_pass.exit_code = 1;
    if (plan.validate_result(false_pass)) return 5;
    JobResult bad_timeout = passed;
    bad_timeout.state = JobState::TimedOut;
    if (plan.validate_result(bad_timeout)) return 6;
    JobResult oversized_log = passed;
    oversized_log.log_excerpt.assign(65537, 'x');
    if (plan.validate_result(oversized_log)) return 7;

    BuildJob unsafe = configure;
    unsafe.job_id = "shell";
    unsafe.arguments = {"-S", ".", "&&", "erase"};
    if (plan.add(unsafe)) return 8;
    unsafe = configure;
    unsafe.job_id = "traversal";
    unsafe.working_directory = "../";
    if (plan.add(unsafe)) return 9;
    unsafe = configure;
    unsafe.job_id = "unknown-tool";
    unsafe.executable = "powershell.exe";
    if (plan.add(unsafe)) return 10;
    unsafe = configure;
    unsafe.job_id = "duplicate";
    unsafe.depends_on = {"missing"};
    if (plan.add(unsafe)) return 11;
    unsafe = configure;
    unsafe.job_id = "zero-timeout";
    unsafe.timeout_seconds = 0;
    if (plan.add(unsafe)) return 12;

    JobResult failed = passed;
    failed.state = JobState::Failed;
    failed.exit_code = 2;
    if (!plan.validate_result(failed) ||
        plan.dependencies_passed("compile", {failed})) return 13;
    return 0;
}
