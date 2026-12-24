#include "mtbx/hi/experiment_ledger.hpp"
#include <cstdio>
#include <fstream>
#include <iostream>
using namespace mtbx::hi::experiment;
static Record sample() {
 Record r{};r.plan.experiment_id="ledger-test";r.plan.baseline_id="old";r.plan.candidate_id="new";
 r.plan.workload_id="scene";r.plan.metric_id="frame";r.plan.metric_unit="ms";
 r.plan.baseline_source_ref="git:old";r.plan.candidate_source_ref="git:new";
 r.plan.expected_correctness_test_ref="test:correctness";r.state=State::Completed;
 r.evaluation.decision=Decision::CandidatePromising;r.evaluation.baseline_mean=10.0;
 r.evaluation.candidate_mean=8.0;r.evaluation.relative_change=-0.2;
 r.evaluation.baseline_samples=3;r.evaluation.candidate_samples=3;
 r.evaluation.explanation="candidate promising for this workload";
 BenchmarkEvidence e{};e.algorithm_id="old";e.workload_id="scene";e.metric_id="frame";
 e.metric_unit="ms";e.hardware_id="hx470";e.compiler_id="msvc";e.build_id="build1";
 e.evidence_ref="bench:1";e.value=10.0;e.samples=3;e.correctness_passed=true;
 e.licence_approved=true;e.isolated_run=true;r.evidence.push_back(e);
 e.algorithm_id="new";e.evidence_ref="bench:2";e.value=8.0;r.evidence.push_back(e);
 return r;
}
int main() {
 const std::string path="mtb_hi_experiment_ledger_test.bin";
 std::remove(path.c_str());auto original=sample();
 if(save_ledger_atomic(path,original).status!=LedgerStatus::Ok)return 1;
 Record loaded{};if(load_ledger(path,loaded).status!=LedgerStatus::Ok)return 2;
 if(loaded.plan.experiment_id!=original.plan.experiment_id||loaded.evidence.size()!=2||
    loaded.evaluation.candidate_mean!=8.0||loaded.failure_reason!=original.failure_reason)return 3;
 if(save_ledger_atomic(path,loaded).status!=LedgerStatus::Ok)return 4;
 {std::fstream f(path,std::ios::binary|std::ios::in|std::ios::out);f.seekp(12);char x=0x55;f.write(&x,1);}
 Record unchanged{};unchanged.plan.experiment_id="unchanged";
 if(load_ledger(path,unchanged).status!=LedgerStatus::Corrupt||unchanged.plan.experiment_id!="unchanged")return 5;
 {std::ofstream f(path,std::ios::binary|std::ios::trunc);f<<"bad";}
 if(load_ledger(path,unchanged).status!=LedgerStatus::LimitExceeded)return 6;
 auto invalid=sample();invalid.plan.candidate_id=invalid.plan.baseline_id;
 if(save_ledger_atomic(path,invalid).status!=LedgerStatus::InvalidRecord)return 7;
 std::remove(path.c_str());
 std::cout<<"experiment_ledger_tests: 7 checks passed\n";return 0;
}
