#include "mtbx/hi/scientific_knowledge.hpp"
#include <cstdio>
using namespace mtbx::hi::patch08;
static Evidence ev(const char* id,const char* src,EvidencePolarity polarity){
    Evidence e{};e.evidence_id=id;e.source_id=src;e.content_hash=std::string("sha256:")+id;
    e.method_version="test-v1";e.method=EvidenceMethod::ControlledExperiment;e.polarity=polarity;
    e.reliability=0.9;e.reproducibility=0.9;e.independently_reviewed=true;
    e.license_cleared=true;e.privacy_cleared=true;return e;
}
int main(){
    KnowledgeClaim c{};c.claim_id="claim-01";c.domain="rendering";
    c.statement="Adaptive history clamp reduces temporal ghosting in the stated workload";
    c.conditions="1080p, thin geometry scene, fixed camera motion, evaluator v1";
    c.lesson="Keep motion-aware rejection thresholds and test disocclusion edges";
    c.evidence={ev("e1","lab-a",EvidencePolarity::Supports),ev("e2","lab-b",EvidencePolarity::Supports)};
    auto r=evaluate_claim(c);
    if(r.status!=ClaimStatus::Supported||!eligible_for_learning(c,r))return 1;
    c.evidence.push_back(ev("e3","lab-c",EvidencePolarity::Refutes));
    c.evidence.push_back(ev("e4","lab-d",EvidencePolarity::Refutes));
    r=evaluate_claim(c);
    if(r.status!=ClaimStatus::Contested||eligible_for_learning(c,r))return 2;
    c.evidence={ev("e1","lab-a",EvidencePolarity::Supports),ev("e2","lab-a",EvidencePolarity::Supports)};
    r=evaluate_claim(c);
    if(r.status==ClaimStatus::Supported)return 3; // Same source is not independent replication.
    c.evidence={ev("e1","lab-a",EvidencePolarity::Supports),ev("e2","lab-b",EvidencePolarity::Supports)};
    c.evidence[0].privacy_cleared=false;
    r=evaluate_claim(c);
    if(r.status==ClaimStatus::Supported||r.excluded_evidence!=1u)return 4;
    c.evidence[0].privacy_cleared=true;
    c.evidence.push_back(c.evidence[0]); // Duplicate evidence ID is counted once.
    r=evaluate_claim(c);
    if(r.status!=ClaimStatus::Supported||r.excluded_evidence!=1u)return 5;
    c.statement.clear();
    if(valid_claim(c))return 6;
    std::puts("scientific_knowledge_tests: 6 checks passed");return 0;
}
