#include "mtbx/hi/approved_experiment_runner.hpp"
#include <iostream>
using namespace mtbx::hi;
static experiment::Record make_plan(){
 experiment::Record r{};r.plan.experiment_id="runner-test";r.plan.baseline_id="baseline";
 r.plan.candidate_id="candidate";r.plan.workload_id="scene";r.plan.metric_id="frame";
 r.plan.metric_unit="ms";r.plan.baseline_source_ref="git:base";r.plan.candidate_source_ref="git:candidate";
 r.plan.expected_correctness_test_ref="test:correctness";r.plan.user_approved=true;
 r.plan.budget.max_wall_time_ms=5000;r.plan.budget.max_memory_bytes=128u*1024u*1024u;
 r.plan.budget.max_cpu_threads=1;r.plan.budget.max_repetitions=3;r.state=experiment::State::Approved;
 return r;
}
int main(){
 auto p=make_plan();runner::Request q{};q.workspace_root="/tmp/mtb-disposable";
 q.executable_relative_path="bin/test";q.workspace_is_disposable=true;
 if(runner::execute_approved_experiment(p,q).status!=runner::Status::SandboxRejected&&
    runner::execute_approved_experiment(p,q).status!=runner::Status::SandboxRejected)return 1;
 auto draft=p;draft.state=experiment::State::Draft;
 if(runner::execute_approved_experiment(draft,q).status!=runner::Status::ApprovalRequired)return 2;
 auto no_approval=p;no_approval.plan.user_approved=false;
 if(runner::execute_approved_experiment(no_approval,q).status!=runner::Status::ApprovalRequired)return 3;
 auto network=p;network.plan.budget.network_allowed=true;
 if(runner::execute_approved_experiment(network,q).status!=runner::Status::NetworkPolicyRejected)return 4;
 auto unsafe=q;unsafe.workspace_is_disposable=false;
 if(runner::execute_approved_experiment(p,unsafe).status!=runner::Status::InvalidWorkspace)return 5;
 auto empty=q;empty.executable_relative_path.clear();
 if(runner::execute_approved_experiment(p,empty).status!=runner::Status::InvalidWorkspace)return 6;
 auto huge=p;huge.plan.budget.max_wall_time_ms=3600001;
 if(runner::execute_approved_experiment(huge,q).status!=runner::Status::UnsupportedResourceBudget)return 7;
 auto tiny=p;tiny.plan.budget.max_memory_bytes=1024;
 if(runner::execute_approved_experiment(tiny,q).status!=runner::Status::UnsupportedResourceBudget)return 8;
 auto invalid=p;invalid.plan.candidate_id=invalid.plan.baseline_id;
 if(runner::execute_approved_experiment(invalid,q).status!=runner::Status::InvalidPlan)return 9;
 auto badout=q;badout.output_limit_bytes=0;
 if(runner::execute_approved_experiment(p,badout).status!=runner::Status::InvalidWorkspace)return 10;
 std::cout<<"approved_experiment_runner_tests: 10 checks passed\n";return 0;
}
