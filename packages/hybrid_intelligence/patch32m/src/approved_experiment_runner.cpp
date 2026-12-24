#include "mtbx/hi/approved_experiment_runner.hpp"
#include <algorithm>
#include <cstdint>
namespace mtbx::hi::runner {
namespace {
Result reject(Status s,const char* message){Result r{};r.status=s;r.message=message;return r;}
}
Result execute_approved_experiment(const experiment::Record& plan,const Request& request){
 const auto valid=experiment::validate_plan(plan.plan);
 if(valid.status!=experiment::Status::Ok)return reject(Status::InvalidPlan,valid.message.c_str());
 if(plan.state!=experiment::State::Approved||!plan.plan.user_approved)
  return reject(Status::ApprovalRequired,"experiment must be explicitly approved before process launch");
 if(plan.plan.budget.network_allowed)
  return reject(Status::NetworkPolicyRejected,"this runner only supports network-disabled execution");
 if(!request.workspace_is_disposable||request.workspace_root.empty()||
    request.workspace_root.size()>4096u||request.executable_relative_path.empty()||
    request.executable_relative_path.size()>4096u||request.output_limit_bytes==0u||
    request.output_limit_bytes>64u*1024u*1024u)
  return reject(Status::InvalidWorkspace,"a bounded disposable workspace and executable path are required");
 if(plan.plan.budget.max_wall_time_ms==0u||plan.plan.budget.max_wall_time_ms>3600000u||
    plan.plan.budget.max_memory_bytes<16u*1024u*1024u||
    plan.plan.budget.max_memory_bytes>64ull*1024ull*1024ull*1024ull)
  return reject(Status::UnsupportedResourceBudget,"approved wall-time or memory budget is outside sandbox limits");
 sandbox::Request child{};
 child.workspace_root=request.workspace_root;
 child.working_directory=request.working_directory;
 child.executable_relative_path=request.executable_relative_path;
 child.workspace_is_disposable=true;
 child.arguments=request.arguments;
 child.network_disabled=true;
 child.limits.timeout_ms=plan.plan.budget.max_wall_time_ms;
 child.limits.memory_bytes=plan.plan.budget.max_memory_bytes;
 child.limits.cpu_seconds=std::max<std::uint64_t>(1u,(plan.plan.budget.max_wall_time_ms+999u)/1000u);
 child.limits.file_bytes=64u*1024u*1024u;
 child.limits.output_bytes=request.output_limit_bytes;
 Result result{};
 result.process=sandbox::execute(child);
 if(result.process.status==sandbox::Status::Completed){
  result.status=Status::Completed;
  result.message="approved experiment process completed in the sandbox; independent attestation and benchmark evidence are still required";
 } else {
  result.status=Status::SandboxRejected;
  result.message=result.process.message;
 }
 return result;
}
const char* status_name(Status s) noexcept {
 switch(s){case Status::Completed:return "Completed";case Status::ApprovalRequired:return "ApprovalRequired";
 case Status::InvalidPlan:return "InvalidPlan";case Status::NetworkPolicyRejected:return "NetworkPolicyRejected";
 case Status::InvalidWorkspace:return "InvalidWorkspace";case Status::UnsupportedResourceBudget:return "UnsupportedResourceBudget";
 case Status::SandboxRejected:return "SandboxRejected";}return "InvalidPlan";
}
}
