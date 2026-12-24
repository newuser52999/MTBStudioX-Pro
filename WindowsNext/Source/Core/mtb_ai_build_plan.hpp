#pragma once
// MTBStudioX Pro — safe, deterministic build/test job planning.
// C++17, header-only. Produces argv-based jobs; it does not spawn processes.
// A platform runner must execute argv directly (never through a shell), enforce
// OS-level timeouts/resource limits, capture bounded logs, and report results.
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace mtb::ai::build {
enum class Tool : std::uint8_t { CMake, CTest, Msvc, Gcc, Clang, ClangTidy, Cppcheck };
enum class Stage : std::uint8_t { Configure, Compile, Test, StaticAnalysis };
enum class JobState : std::uint8_t { Planned, Running, Passed, Failed, TimedOut, Cancelled, Blocked };

struct BuildJob {
    std::string job_id;
    Tool tool = Tool::CMake;
    Stage stage = Stage::Configure;
    std::string executable;
    std::vector<std::string> arguments;
    std::string working_directory;
    std::string source_revision;
    std::uint32_t timeout_seconds = 0;
    std::size_t max_log_bytes = 0;
    std::vector<std::string> depends_on;
};
struct JobResult {
    std::string job_id;
    JobState state = JobState::Planned;
    int exit_code = -1;
    bool timed_out = false;
    std::string log_excerpt;
    std::string artifact_hash;
    std::string source_revision;
};

inline bool safe_relative_directory(const std::string& path) {
    if (path.empty() || path.size() > 256 || path.front() == '/' ||
        path.find('\\') != std::string::npos || path.find(':') != std::string::npos)
        return false;
    std::size_t start = 0;
    while (start < path.size()) {
        const auto end = path.find('/', start);
        const auto part = path.substr(start, end == std::string::npos
            ? std::string::npos : end - start);
        if (part.empty() || part == "." || part == "..") return false;
        start = end == std::string::npos ? path.size() : end + 1;
    }
    return true;
}
inline bool allowed_executable(Tool tool, const std::string& executable) {
    switch (tool) {
    case Tool::CMake: return executable == "cmake" || executable == "cmake.exe";
    case Tool::CTest: return executable == "ctest" || executable == "ctest.exe";
    case Tool::Msvc: return executable == "cl.exe";
    case Tool::Gcc: return executable == "g++" || executable == "g++.exe";
    case Tool::Clang: return executable == "clang++" || executable == "clang++.exe";
    case Tool::ClangTidy: return executable == "clang-tidy" || executable == "clang-tidy.exe";
    case Tool::Cppcheck: return executable == "cppcheck" || executable == "cppcheck.exe";
    }
    return false;
}
inline bool safe_argument(const std::string& arg) {
    if (arg.empty() || arg.size() > 2048) return false;
    // The executor must not use a shell; also reject control chars/operators.
    for (const unsigned char c : arg)
        if (c < 0x20 || c == 0x7f || c == ';' || c == '|' ||
            c == '&' || c == '$' || c == '<' || c == '>' ||
            c == '\n' || c == '\r') return false;
    return true;
}

class BuildPlan {
    std::vector<BuildJob> jobs_;
    static constexpr std::size_t kMaxJobs = 64;
public:
    const std::vector<BuildJob>& jobs() const noexcept { return jobs_; }
    bool add(const BuildJob& job, std::string* reason = nullptr) {
        auto fail = [&](const char* why) {
            if (reason) *reason = why;
            return false;
        };
        if (jobs_.size() >= kMaxJobs) return fail("Build plan capacity reached.");
        if (job.job_id.empty() || job.job_id.size() > 96)
            return fail("Invalid job identifier.");
        if (!allowed_executable(job.tool, job.executable))
            return fail("Executable is not allowlisted for the selected tool.");
        if (!safe_relative_directory(job.working_directory))
            return fail("Working directory must be a safe relative path inside the checkout.");
        if (job.source_revision.empty() || job.source_revision.size() > 128)
            return fail("A bounded source revision is required.");
        if (job.timeout_seconds == 0 || job.timeout_seconds > 7200)
            return fail("Timeout must be between 1 and 7200 seconds.");
        if (job.max_log_bytes == 0 || job.max_log_bytes > 4u * 1024u * 1024u)
            return fail("Log cap must be between 1 byte and 4 MiB.");
        if (job.arguments.size() > 128) return fail("Too many command arguments.");
        for (const auto& arg : job.arguments)
            if (!safe_argument(arg)) return fail("Unsafe or oversized command argument.");
        if (std::any_of(jobs_.begin(), jobs_.end(), [&](const BuildJob& old) {
                return old.job_id == job.job_id;
            })) return fail("Duplicate job identifier.");
        for (const auto& dep : job.depends_on) {
            const auto found = std::find_if(jobs_.begin(), jobs_.end(),
                [&](const BuildJob& old) { return old.job_id == dep; });
            if (found == jobs_.end()) return fail("Dependencies must refer to earlier planned jobs.");
        }
        jobs_.push_back(job);
        if (reason) reason->clear();
        return true;
    }
    bool validate_result(const JobResult& result, std::string* reason = nullptr) const {
        auto fail = [&](const char* why) {
            if (reason) *reason = why;
            return false;
        };
        const auto it = std::find_if(jobs_.begin(), jobs_.end(),
            [&](const BuildJob& job) { return job.job_id == result.job_id; });
        if (it == jobs_.end()) return fail("Result references an unknown job.");
        if (result.source_revision != it->source_revision)
            return fail("Result source revision does not match the planned job.");
        if (result.log_excerpt.size() > it->max_log_bytes)
            return fail("Captured log exceeds the configured bound.");
        if (result.artifact_hash.size() > 128)
            return fail("Artifact hash exceeds the configured bound.");
        if (static_cast<unsigned>(result.state) > static_cast<unsigned>(JobState::Blocked))
            return fail("Invalid job state.");
        if (result.state == JobState::Passed && (result.exit_code != 0 || result.timed_out))
            return fail("A passed job must have exit code zero and must not have timed out.");
        if (result.state == JobState::TimedOut && !result.timed_out)
            return fail("TimedOut state requires timed_out=true.");
        if (result.state == JobState::Failed && (result.exit_code == 0 || result.timed_out))
            return fail("Failed state requires a nonzero exit code and no timeout.");
        return true;
    }
    bool dependencies_passed(const std::string& job_id,
                             const std::vector<JobResult>& results) const {
        const auto job = std::find_if(jobs_.begin(), jobs_.end(),
            [&](const BuildJob& j) { return j.job_id == job_id; });
        if (job == jobs_.end()) return false;
        for (const auto& dep : job->depends_on) {
            const auto result = std::find_if(results.begin(), results.end(),
                [&](const JobResult& r) { return r.job_id == dep; });
            if (result == results.end() || result->state != JobState::Passed ||
                result->exit_code != 0 || result->timed_out) return false;
        }
        return true;
    }
};
} // namespace mtb::ai::build
