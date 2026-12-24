#include "../Source/Core/mtb_ai_windows_process_runner.hpp"
#ifdef _WIN32
#include <string>

int wmain(int argc, wchar_t** argv) {
    using namespace mtb::ai::build;
    if (argc != 3) return 90; // argv[1]=absolute cmake.exe, argv[2]=checkout root

    BuildPlan plan;
    BuildJob job;
    job.job_id = "cmake-version";
    job.tool = Tool::CMake;
    job.stage = Stage::Configure;
    job.executable = "cmake.exe";
    job.arguments = {"--version"};
    job.working_directory = "WindowsNext";
    job.source_revision = "runner-smoke-revision";
    job.timeout_seconds = 30;
    job.max_log_bytes = 16384;
    if (!plan.add(job)) return 1;

    WindowsToolPaths tools;
    tools.absolute_paths.emplace(Tool::CMake, argv[1]);
    WindowsRunOptions options;
    options.checkout_root = argv[2];
    WindowsProcessRunner runner(plan, std::move(tools), std::move(options));
    const auto result = runner.run(job);
    std::string reason;
    if (!plan.validate_result(result, &reason)) return 2;
    if (result.state != JobState::Passed || result.exit_code != 0 ||
        result.timed_out || result.log_excerpt.empty()) return 3;

    // A tool-path mismatch must be blocked before process creation.
    auto bad = job;
    bad.executable = "cl.exe";
    const auto blocked = runner.run(bad);
    if (blocked.state != JobState::Blocked) return 4;
    return 0;
}
#else
int main() { return 0; }
#endif
