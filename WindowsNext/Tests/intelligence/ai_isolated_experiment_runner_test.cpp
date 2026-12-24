#include "../../Source/Core/intelligence/ai_isolated_experiment_runner.hpp"
#include <iostream>
#include <string>
using namespace mtb::ai::v2::experiment;
static ExperimentJob valid_job(){
 ExperimentJob j;j.job_id="job-001";j.plan_id="plan-001";j.source_revision="abc123";
 j.artifact_sha256=std::string(64,'a');j.working_directory="experiments/job-001";
 j.executable_relative_path="bin/benchmark.exe";j.arguments={"--case","mesh-a"};
 j.environment_allowlist={"PATH","TEMP"};j.explicit_user_approval=true;
 j.approval_id="approval-001";j.approval_scope="job-001 only";j.approval_expiry_utc="2026-12-24T12:00:00Z";return j;
}
int main(){
 auto j=valid_job();auto good=ExperimentJobPolicy::validate(j);
 if(!good.accepted||good.status!=ExecutionStatus::ReadyForSandbox)return 1;
 auto pending=j;pending.explicit_user_approval=false;
 auto approval=ExperimentJobPolicy::validate(pending);
 if(!approval.accepted||approval.status!=ExecutionStatus::AwaitingApproval)return 2;
 auto traversal=j;traversal.executable_relative_path="../outside/runner.exe";if(ExperimentJobPolicy::validate(traversal).accepted)return 3;
 auto absolute=j;absolute.executable_relative_path="/tmp/runner";if(ExperimentJobPolicy::validate(absolute).accepted)return 4;
 auto network=j;network.network_access=true;if(ExperimentJobPolicy::validate(network).accepted)return 5;
 auto writable=j;writable.read_only_source_mount=false;if(ExperimentJobPolicy::validate(writable).accepted)return 6;
 auto unisolated=j;unisolated.isolated_output_directory=false;if(ExperimentJobPolicy::validate(unisolated).accepted)return 7;
 auto limits=j;limits.limits.memory_megabytes=65536;if(ExperimentJobPolicy::validate(limits).accepted)return 8;
 auto hash=j;hash.artifact_sha256=std::string(64,'z');if(ExperimentJobPolicy::validate(hash).accepted)return 9;
 auto env=j;env.environment_allowlist={"PATH;SECRET"};if(ExperimentJobPolicy::validate(env).accepted)return 10;
 auto args=j;args.arguments.resize(129,"x");if(ExperimentJobPolicy::validate(args).accepted)return 11;
 std::cout<<"Isolated experiment runner policy tests passed.\n";return 0;
}
