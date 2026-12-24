#include "../../Source/Core/intelligence/ai_isolated_experiment_runner.hpp"

#include <iostream>
#include <string>

using namespace mtb::ai::v2::experiment;

static ExperimentJob valid_job() {
    ExperimentJob job;
    job.job_id = "job-001";
    job.plan_id = "improve:meshlet:scene-a:bench-v1";
    job.source_revision = "abc123";
    job.artifact_sha256 = std::string(64, 'a');
    job.working_directory = "experiments/job-001";
    job.executable_relative_path = "bin/benchmark.exe";
    job.arguments = {"--case", "mesh-a"};
    job.environment_allowlist = {"PATH", "TEMP"};
    job.explicit_user_approval = true;
    job.approval_id = "approval-001";
    job.approval_scope = "job-001 only; benchmark mesh-a";
    job.approval_expiry_utc = "2026-12-24T12:00:00Z";
    return job;
}

int main() {
    auto job = valid_job();
    const auto good = ExperimentJobPolicy::validate(job);
    if (!good.accepted || good.status != ExecutionStatus::ReadyForSandbox) return 1;

    auto pending = job;
    pending.explicit_user_approval = false;
    const auto approval = ExperimentJobPolicy::validate(pending);
    if (!approval.accepted || approval.status != ExecutionStatus::AwaitingApproval) return 2;

    auto traversal = job;
    traversal.executable_relative_path = "../outside/runner.exe";
    if (ExperimentJobPolicy::validate(traversal).accepted) return 3;

    auto absolute = job;
    absolute.executable_relative_path = "/tmp/runner";
    if (ExperimentJobPolicy::validate(absolute).accepted) return 4;

    auto shell = job;
    shell.arguments = {"&&", "curl", "https://example.org"};
    // argv content is not shell-expanded; network is separately prohibited.
    if (!ExperimentJobPolicy::validate(shell).accepted) return 5;

    auto network = job;
    network.network_access = true;
    if (ExperimentJobPolicy::validate(network).accepted) return 6;

    auto writable_source = job;
    writable_source.read_only_source_mount = false;
    if (ExperimentJobPolicy::validate(writable_source).accepted) return 7;

    auto unisolated = job;
    unisolated.isolated_output_directory = false;
    if (ExperimentJobPolicy::validate(unisolated).accepted) return 8;

    auto bad_limits = job;
    bad_limits.limits.memory_megabytes = 65536;
    if (ExperimentJobPolicy::validate(bad_limits).accepted) return 9;

    auto bad_hash = job;
    bad_hash.artifact_sha256 = std::string(64, 'z');
    if (ExperimentJobPolicy::validate(bad_hash).accepted) return 10;

    auto bad_env = job;
    bad_env.environment_allowlist = {"PATH;SECRET"};
    if (ExperimentJobPolicy::validate(bad_env).accepted) return 11;

    auto too_many_args = job;
    too_many_args.arguments.resize(129, "x");
    if (ExperimentJobPolicy::validate(too_many_args).accepted) return 12;

    std::cout << "Isolated experiment runner policy tests passed.\n";
    return 0;
}
