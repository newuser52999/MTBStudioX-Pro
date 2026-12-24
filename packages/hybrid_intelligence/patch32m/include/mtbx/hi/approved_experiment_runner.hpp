#pragma once
#include "mtbx/hi/experiment_governance.hpp"
#include "mtbx/hi/sandbox_executor.hpp"
#include <string>
#include <vector>
namespace mtbx::hi::runner {
enum class Status : unsigned char {
 Completed, ApprovalRequired, InvalidPlan, NetworkPolicyRejected,
 InvalidWorkspace, UnsupportedResourceBudget, SandboxRejected
};
struct Request {
 std::string workspace_root;
 std::string working_directory{"."};
 std::string executable_relative_path;
 std::vector<std::string> arguments;
 bool workspace_is_disposable{false};
 std::size_t output_limit_bytes{1024u*1024u};
};
struct Result {
 Status status{Status::InvalidPlan};
 sandbox::Result process{};
 std::string message;
};
[[nodiscard]] Result execute_approved_experiment(
 const experiment::Record& plan,const Request& request);
[[nodiscard]] const char* status_name(Status) noexcept;
}
