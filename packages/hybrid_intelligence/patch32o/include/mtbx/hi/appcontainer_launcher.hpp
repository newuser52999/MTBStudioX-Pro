#pragma once
#include "mtbx/hi/windows_job_controls.hpp"
#include <cstdint>
#include <string>
#include <utility>
#include <vector>
namespace mtbx::hi::appcontainer {
enum class Status : unsigned char {
 Completed, InvalidRequest, ApprovalRequired, NotDisposable, PlatformUnsupported, ProfileFailed, WorkspaceAclFailed,
 ExecutableAclFailed, JobSetupFailed, AttributeSetupFailed, ProcessCreateFailed,
 JobAssignFailed, ResumeFailed, TimedOut, WaitFailed, ExitCodeFailed
};
struct EnvironmentVariable { std::wstring name; std::wstring value; };
[[nodiscard]] bool build_environment_block(
 const std::vector<EnvironmentVariable>& variables,std::vector<wchar_t>& block) noexcept;
struct Request {
 bool explicitly_approved{false};
 bool workspace_is_disposable{false};
 std::wstring workspace_root;
 std::wstring executable_relative_path;
 std::wstring working_directory_relative_path{L"."};
 std::wstring profile_name;
 std::vector<std::wstring> arguments;
 std::vector<EnvironmentVariable> environment;
 windows_job::Limits limits{};
 std::uint32_t timeout_ms{300000u};
};
struct Result {
 Status status{Status::InvalidRequest};
 std::uint32_t exit_code{0u};
 std::uint32_t native_error{0u};
 std::wstring message;
};
[[nodiscard]] bool validate_request(const Request&) noexcept;
[[nodiscard]] Result execute(const Request&) noexcept;
[[nodiscard]] const wchar_t* status_name(Status) noexcept;
}
