#include "mtbx/hi/canonical_record.hpp"
#include <iostream>
#include <string>

using namespace mtbx::hi::learning;
namespace {
LearningRecord sample(){
    LearningRecord r{};
    r.record_id="pending";
    r.algorithm_name="A*";
    r.algorithm_version="1.0";
    r.source_commit_or_hash="source:abc123";
    r.workload="32x32 grid";
    r.environment="CPU deterministic";
    r.expected_result="shortest path";
    r.observed_result="shortest path";
    r.useful_lesson="Use admissible octile heuristic for 8-way movement.";
    r.licence="MIT";
    r.author_or_source="MTBStudioX internal test";
    r.outcome=Outcome::Success;
    r.evidence=EvidenceKind::Reproduced;
    r.root_cause_confidence=1.0;
    return r;
}
}
int main(){
    auto a=sample();
    if(!assign_content_id(a).valid) return 1;
    const std::string id=a.record_id;
    if(id.size()!=64u) return 2;
    if(!verify_content_id(a).valid) return 3;
    auto b=a;
    b.record_id="different-existing-id";
    if(!assign_content_id(b).valid || b.record_id!=id) return 4;
    b.useful_lesson+=" Changed.";
    if(verify_content_id(b).valid) return 5;
    b=a;
    b.algorithm_version="1.1";
    if(!assign_content_id(b).valid || b.record_id==id) return 6;
    b=a;
    b.root_cause_confidence=-0.0;
    if(!assign_content_id(b).valid || b.record_id!=id) return 7;
    b=a;
    b.root_cause_confidence=1.1;
    if(assign_content_id(b).valid) return 8;
    b=a;
    b.measurement.value=0.0;
    b.measurement.metric="latency";
    b.measurement.unit="ms";
    b.measurement.sample_count=1u;
    if(!assign_content_id(b).valid) return 9;
    if(!verify_content_id(b).valid) return 10;
    b.record_id[0]='Z';
    if(verify_content_id(b).valid) return 11;
    std::cout<<"canonical_record_tests: 11 checks passed\n";
    return 0;
}
