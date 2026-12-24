#pragma once
// MTBStudioX Pro — policy gate and adapter contract for isolated AI experiments.
// This layer validates jobs only. A platform sandbox executor must implement the adapter.
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace mtb::ai::v2::experiment {
enum class ExecutionStatus : std::uint8_t { Rejected, AwaitingApproval, ReadyForSandbox, Succeeded, Failed, TimedOut, Cancelled };
struct ResourceLimits {
 std::uint32_t timeout_seconds=300, memory_megabytes=1024, cpu_milliseconds=300000;
 std::uint32_t max_processes=1, max_output_bytes=1024u*1024u;
};
struct ExperimentJob {
 std::string job_id, plan_id, source_revision, artifact_sha256, working_directory, executable_relative_path;
 std::vector<std::string> arguments, environment_allowlist;
 ResourceLimits limits;
 bool network_access=false, read_only_source_mount=true, isolated_output_directory=true;
 bool explicit_user_approval=false;
 std::string approval_id, approval_scope, approval_expiry_utc;
};
struct ValidationResult { bool accepted=false; ExecutionStatus status=ExecutionStatus::Rejected; std::string reason; };
class ExperimentJobPolicy final {
 static bool bounded_nonempty(const std::string& v,std::size_t n){return !v.empty()&&v.size()<=n;}
 static bool safe_relative_path(const std::string& p) {
  if(p.empty()||p.size()>512||p.front()=='/'||p.front()=='\\'||p.find(':')!=std::string::npos||p.find('\\')!=std::string::npos)return false;
  std::size_t s=0;while(s<=p.size()){auto e=p.find('/',s);auto part=p.substr(s,e==std::string::npos?std::string::npos:e-s);
   if(part.empty()||part=="."||part=="..")return false;if(e==std::string::npos)break;s=e+1;}return true;
 }
 static bool safe_environment_name(const std::string& n) {
  if(n.empty()||n.size()>64)return false;for(unsigned char c:n)if(!((c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='_'))return false;return true;
 }
public:
 static ValidationResult validate(const ExperimentJob& j) {
  if(!bounded_nonempty(j.job_id,128)||!bounded_nonempty(j.plan_id,256)||!bounded_nonempty(j.source_revision,128)||!bounded_nonempty(j.artifact_sha256,64)||j.artifact_sha256.size()!=64)
   return {false,ExecutionStatus::Rejected,"Invalid job identity, source revision or SHA-256 artifact identity."};
  for(unsigned char c:j.artifact_sha256)if(!((c>='0'&&c<='9')||(c>='a'&&c<='f')||(c>='A'&&c<='F')))return {false,ExecutionStatus::Rejected,"Invalid SHA-256 characters."};
  if(!bounded_nonempty(j.working_directory,1024)||!safe_relative_path(j.executable_relative_path))return {false,ExecutionStatus::Rejected,"Working directory or executable path is invalid."};
  if(j.arguments.size()>128)return {false,ExecutionStatus::Rejected,"Argument count exceeds policy."};
  for(const auto& a:j.arguments)if(a.size()>4096||a.find('\0')!=std::string::npos)return {false,ExecutionStatus::Rejected,"Argument exceeds policy bounds."};
  if(j.environment_allowlist.size()>32)return {false,ExecutionStatus::Rejected,"Environment allowlist exceeds policy."};
  for(const auto& n:j.environment_allowlist)if(!safe_environment_name(n))return {false,ExecutionStatus::Rejected,"Invalid environment variable name."};
  const auto& l=j.limits;
  if(l.timeout_seconds==0||l.timeout_seconds>3600||l.memory_megabytes<64||l.memory_megabytes>32768||l.cpu_milliseconds==0||l.cpu_milliseconds>3600000||l.max_processes==0||l.max_processes>8||l.max_output_bytes==0||l.max_output_bytes>16u*1024u*1024u)
   return {false,ExecutionStatus::Rejected,"Resource limits are outside permitted bounds."};
  if(j.network_access)return {false,ExecutionStatus::Rejected,"Network access is disabled for autonomous experiments."};
  if(!j.read_only_source_mount||!j.isolated_output_directory)return {false,ExecutionStatus::Rejected,"Read-only source and isolated output directory are mandatory."};
  if(!j.explicit_user_approval||!bounded_nonempty(j.approval_id,128)||!bounded_nonempty(j.approval_scope,256)||!bounded_nonempty(j.approval_expiry_utc,64))
   return {true,ExecutionStatus::AwaitingApproval,"Explicit scoped and expiring user approval is required."};
  return {true,ExecutionStatus::ReadyForSandbox,"Policy passed; dispatch only to an OS-enforced sandbox, never the MTB host process."};
 }
};
struct ExecutionEvidence {
 ExecutionStatus status=ExecutionStatus::Rejected;
 std::string job_id, artifact_sha256, sandbox_image, executor_version, stdout_excerpt, stderr_excerpt, output_sha256;
 std::uint32_t exit_code=0; std::uint64_t elapsed_milliseconds=0, peak_memory_bytes=0;
 std::string failure_reason;
};
// Implementations must enforce OS sandboxing, quotas, process-tree cancellation,
// no network, no host credentials, and strict output containment.
class ISandboxExperimentExecutor {
public:
 virtual ~ISandboxExperimentExecutor()=default;
 virtual ExecutionEvidence execute(const ExperimentJob& job)=0;
 virtual bool cancel(const std::string& job_id)=0;
};
} // namespace mtb::ai::v2::experiment
