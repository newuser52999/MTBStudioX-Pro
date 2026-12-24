#include "mtbx/hi/storage_retirement.hpp"
namespace mtbx::hi::patch09 {
RetirementDecision evaluate_retirement(const AlgorithmArtifact& a,const RetirementPolicy& p) noexcept {
    if(a.pinned)return {RetirementStatus::BlockedPinned,"artifact is explicitly pinned"};
    if(a.has_unique_capability)return {RetirementStatus::BlockedUniqueCapability,"algorithm provides a unique capability"};
    if(a.required_by_active_dependency)return {RetirementStatus::BlockedDependency,"active dependency still requires this artifact"};
    if(!a.replacement_available||!a.replacement_passed_regression_suite||
       !a.replacement_is_strictly_better_for_declared_workload)
        return {RetirementStatus::Retain,"no verified superior replacement for the declared workload"};
    if(p.retain_if_fallback_value&&a.fallback_value_demonstrated)
        return {RetirementStatus::Retain,"older algorithm remains a demonstrated useful fallback"};
    if(a.evidence!=EvidenceState::Verified||a.evidence_digest.empty()||
       a.workload_conditions.empty()||a.failure_or_replacement_reason.empty())
        return {RetirementStatus::BlockedEvidence,"verified evidence, digest, conditions and reason are required"};
    if(a.lesson.empty())return {RetirementStatus::BlockedNoLesson,"durable explanatory lesson is required"};
    if(a.artifact_uri.empty()||a.algorithm_id.empty()||a.version.empty())
        return {RetirementStatus::BlockedEvidence,"artifact identity and restore reference are required"};
    if(a.stored_bytes<p.minimum_reclaim_bytes)
        return {RetirementStatus::Retain,"reclaimed storage would be below configured minimum"};
    if(p.require_storage_pressure&&a.stored_bytes<=p.storage_pressure_threshold_bytes)
        return {RetirementStatus::BlockedNoSpacePressure,"storage pressure threshold has not been exceeded"};
    return {RetirementStatus::Eligible,"replacement validated; lesson can be preserved before artifact removal"};
}
RetirementResult retire_algorithm(const AlgorithmArtifact& a,const RetirementPolicy& p,IRetirementStore& store) noexcept {
    const auto decision=evaluate_retirement(a,p);
    if(!decision.eligible())return {decision.status,{},0u};
    LearningRecord record{};
    record.algorithm_id=a.algorithm_id;record.retired_version=a.version;
    record.replacement_id="replacement_verified_by_external_evaluation";
    record.evidence_digest=a.evidence_digest;record.workload_conditions=a.workload_conditions;
    record.reason=a.failure_or_replacement_reason;record.lesson=a.lesson;
    record.restore_uri=a.artifact_uri;record.reclaimed_bytes=a.stored_bytes;
    std::string record_id,digest;
    if(!store.persist_learning_record(record,record_id,digest)||record_id.empty()||digest.empty())
        return {RetirementStatus::LearningRecordFailed,{},0u};
    if(!store.verify_learning_record(record_id,digest))
        return {RetirementStatus::LearningRecordUnverified,record_id,0u};
    if(!store.remove_artifact(a.artifact_uri))
        return {RetirementStatus::ArtifactRemovalFailed,record_id,0u};
    return {RetirementStatus::Retired,record_id,a.stored_bytes};
}
} // namespace mtbx::hi::patch09
