#include "mtbx/hi/algorithm_discovery.hpp"
#include <cmath>
namespace mtbx::hi::patch11 {
Evaluation evaluate_candidate(const Candidate& c,const Policy& p) noexcept {
 if(c.algorithm_id.empty()||c.version.empty()) return {Outcome::RejectIdentity,Stage::Rejected,0.0,false,"candidate identity and version are required"};
 if(c.workload_id.empty()||c.workload_id!=p.workload_id) return {Outcome::RejectWorkload,Stage::Rejected,0.0,false,"candidate must be evaluated on the declared target workload"};
 if(!c.source_verified||c.source_uri.empty()||!c.evidence_verified||c.evidence_digest.empty()||!c.sandbox_isolated) return {Outcome::RejectProvenance,Stage::Rejected,0.0,false,"verified source, evidence digest and isolated sandbox are mandatory"};
 if(!c.license_commercially_approved||c.license_id.empty()) return {Outcome::RejectLicense,Stage::Rejected,0.0,false,"commercial licence evidence is not approved"};
 if(!c.regression_passed) return {Outcome::RejectRegression,Stage::Rejected,0.0,false,"candidate regression suite did not pass"};
 if(!std::isfinite(c.baseline_score)||!std::isfinite(c.candidate_score)||!std::isfinite(c.stability)||!std::isfinite(p.minimum_improvement)||!std::isfinite(p.minimum_stability)||c.baseline_score<0.0||c.baseline_score>1.0||c.candidate_score<0.0||c.candidate_score>1.0||c.stability<0.0||c.stability>1.0||p.minimum_improvement<0.0||p.minimum_improvement>1.0||p.minimum_stability<0.0||p.minimum_stability>1.0) return {Outcome::RejectInvalidScore,Stage::Rejected,0.0,false,"scores and policy thresholds must be finite normalized values"};
 if(c.stability<p.minimum_stability) return {Outcome::RejectStability,Stage::Rejected,0.0,false,"stability is below the workload policy floor"};
 if(p.memory_budget_bytes==0u||c.estimated_memory_bytes>p.memory_budget_bytes) return {Outcome::RejectMemory,Stage::Rejected,0.0,false,"candidate exceeds or has no valid memory budget"};
 const double improvement=c.candidate_score-c.baseline_score;
 if(improvement<p.minimum_improvement) return {Outcome::RejectNoImprovement,Stage::Rejected,improvement,false,"candidate does not meet the minimum measured improvement"};
 if(c.lesson.empty()) return {Outcome::RejectIncompleteLesson,Stage::Rejected,improvement,false,"record the reason, limitations and reusable lesson before approval"};
 return {Outcome::EligibleForApproval,Stage::AwaitingApproval,improvement,true,"eligible for human review only; no automatic activation or retirement"};
}
LearningRecord make_learning_record(const Candidate& c,const Evaluation& e) {
 LearningRecord r{};r.algorithm_id=c.algorithm_id;r.version=c.version;r.workload_id=c.workload_id;r.evidence_digest=c.evidence_digest;r.lesson=c.lesson;r.reason=e.reason;r.outcome=e.outcome;r.baseline_score=c.baseline_score;r.candidate_score=c.candidate_score;return r;
}
} // namespace mtbx::hi::patch11
