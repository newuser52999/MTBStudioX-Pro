#pragma once
// MTBStudioX Pro — policy gate and adapter contract for isolated AI experiments.
// This layer validates jobs only. A platform sandbox executor must implement the adapter.
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace mtb::ai::v2::experiment {

enum class ExecutionStatus : std::uint8_t {
    Rejected, AwaitingApproval, ReadyForSandbox, Succeeded, Failed, TimedOut, Cancelled
};

struct ResourceLimits {
    std::uint32_t timeout_seconds = 300;
    std::uint32_t memory_megabytes = 1024;
    std::uint32_t cpu_milliseconds = 300000;
    std::uint32_t max_processes = 1;
    std::uint32_t max_output_bytes = 1024u * 1024u;
};

struct ExperimentJob {
    std::string job_id;
    std::string plan_id;
    std::string source_revision;
    std::string artifact_sha256;
    std::string working_directory; // Must be a dedicated, newly-created job directory.
    std::string executable_relative_path;
    std::vector<std::string> arguments; // Passed as argv; never concatenated into a shell command.
    std::vector<std::string> environment_allowlist;
    ResourceLimits limits;
    bool network_access = false;
    bool read_only_source_mount = true;
    bool isolated_output_directory = true;
    bool explicit_user_approval = false;
    std::string approval_id;
    std::string approval_scope;
    std::string approval_expiry_utc;
};

struct ValidationResult {
    bool accepted = false;
    ExecutionStatus status = ExecutionStatus::Rejected;
    std::string reason;
};

class ExperimentJobPolicy final {
    static bool bounded_nonempty(const std::string& value, std::size_t max) {
        return !value.empty() && value.size() <= max;
    }
    static bool safe_relative_path(const std::string& path) {
        if (path.empty() || path.size() > 512 || path.front() == '/' ||
            path.front() == '\\' || path.find(':') != std::string::npos ||
            path.find('\\') != std::string::npos) return false;
        std::size_t start = 0;
        while (start <= path.size()) {
            const auto end = path.find('/', start);
            const auto part = path.substr(start,
                end == std::string::npos ? std::string::npos : end - start);
            if (part.empty() || part == "." || part == "..") return false;
            if (end == std::string::npos) break;
            start = end + 1;
        }
        return true;
    }
    static bool safe_environment_name(const std::string& name) {
        if (name.empty() || name.size() > 64) return false;
        for (unsigned char c : name)
            if (!((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_'))
                return false;
        return true;
    }
public:
    static ValidationResult validate(const ExperimentJob& job) {
        if (!bounded_nonempty(job.job_id, 128) ||
            !bounded_nonempty(job.plan_id, 256) ||
            !bounded_nonempty(job.source_revision, 128) ||
            !bounded_nonempty(job.artifact_sha256, 64) ||
            job.artifact_sha256.size() != 64)
            return {false, ExecutionStatus::Rejected, "Job identity, source revision or SHA-256 artifact identity is invalid."};
        for (unsigned char c : job.artifact_sha256)
            if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') ||
                  (c >= 'A' && c <= 'F')))
                return {false, ExecutionStatus::Rejected, "Artifact SHA-256 contains invalid characters."};
        if (!bounded_nonempty(job.working_directory, 1024) ||
            !safe_relative_path(job.executable_relative_path))
            return {false, ExecutionStatus::Rejected, "Working directory or executable path is invalid; executable must be relative and traversal-free."};
        if (job.arguments.size() > 128)
            return {false, ExecutionStatus::Rejected, "Argument count exceeds policy."};
        for (const auto& arg : job.arguments)
            if (arg.size() > 4096 || arg.find('\0') != std::string::npos)
                return {false, ExecutionStatus::Rejected, "Argument exceeds policy bounds."};
        if (job.environment_allowlist.size() > 32)
            return {false, ExecutionStatus::Rejected, "Environment allowlist exceeds policy."};
        for (const auto& name : job.environment_allowlist)
            if (!safe_environment_name(name))
                return {false, ExecutionStatus::Rejected, "Environment allowlist contains an invalid variable name."};
        const auto& l = job.limits;
        if (l.timeout_seconds == 0 || l.timeout_seconds > 3600 ||
            l.memory_megabytes < 64 || l.memory_megabytes > 32768 ||
            l.cpu_milliseconds == 0 || l.cpu_milliseconds > 3600000 ||
            l.max_processes == 0 || l.max_processes > 8 ||
            l.max_output_bytes == 0 || l.max_output_bytes > 16u * 1024u * 1024u)
            return {false, ExecutionStatus::Rejected, "Resource limits are outside the permitted range."};
        if (job.network_access)
            return {false, ExecutionStatus::Rejected, "Network access is disabled for autonomous experiments."};
        if (!job.read_only_source_mount || !job.isolated_output_directory)
            return {false, ExecutionStatus::Rejected, "Source must be read-only and outputs must be isolated per job."};
        if (!job.explicit_user_approval || !bounded_nonempty(job.approval_id, 128) ||
            !bounded_nonempty(job.approval_scope, 256) ||
            !bounded_nonempty(job.approval_expiry_utc, 64))
            return {true, ExecutionStatus::AwaitingApproval, "Valid experiment job, but explicit scoped user approval is required before execution."};
        return {true, ExecutionStatus::ReadyForSandbox, "Policy checks passed. Dispatch only to a platform sandbox executor; never execute in the MTB host process."};
    }
};

struct ExecutionEvidence {
    ExecutionStatus status = ExecutionStatus::Rejected;
    std::string job_id;
    std::string artifact_sha256;
    std::string sandbox_image;
    std::string executor_version;
    std::string stdout_excerpt;
    std::string stderr_excerpt;
    std::string output_sha256;
    std::uint32_t exit_code = 0;
    std::uint64_t elapsed_milliseconds = 0;
    std::uint64_t peak_memory_bytes = 0;
    std::string failure_reason;
};

// Platform implementations must enforce OS-level sandboxing, resource quotas,
// process-tree cancellation, no network, no host credentials and output containment.
class ISandboxExperimentExecutor {
public:
    virtual ~ISandboxExperimentExecutor() = default;
    virtual ExecutionEvidence execute(const ExperimentJob& job) = 0;
    virtual bool cancel(const std::string& job_id) = 0;
};

} // namespace mtb::ai::v2::experiment
