#include "mtbx/hi/storage_retirement.hpp"
#include <cstdio>
#include <string>
using namespace mtbx::hi::patch09;
struct FakeStore final : IRetirementStore {
 bool persist_ok{true},verify_ok{true},remove_ok{true},persisted{false},removed{false};
 std::string saved_uri;
 bool persist_learning_record(const LearningRecord& r,std::string& id,std::string& digest) noexcept override {
  if(!persist_ok)return false;
  persisted=!r.lesson.empty()&&!r.reason.empty()&&!r.replacement_id.empty()&&!r.replacement_version.empty();
  saved_uri=r.restore_uri;id="record-001";digest="digest-001";return persisted;
 }
 bool verify_learning_record(const std::string& id,const std::string& digest) noexcept override {
  return verify_ok&&persisted&&id=="record-001"&&digest=="digest-001";
 }
 bool remove_artifact(const std::string& uri) noexcept override {
  if(!remove_ok||!persisted||uri!=saved_uri)return false;
  removed=true;return true;
 }
};
static AlgorithmArtifact candidate() {
 AlgorithmArtifact a{};a.algorithm_id="legacy-denoiser";a.version="1.2";a.artifact_uri="models/legacy.bin";
 a.replacement_algorithm_id="denoiser-v2";a.replacement_version="2.0";
 a.stored_bytes=1024u*1024u*700u;a.replacement_available=true;a.replacement_passed_regression_suite=true;
 a.replacement_is_strictly_better_for_declared_workload=true;a.evidence=EvidenceState::Verified;
 a.evidence_digest="sha256:evidence";a.workload_conditions="4K film grain benchmark, fixed test corpus";
 a.failure_or_replacement_reason="higher memory use and worse artifact score on declared corpus";
 a.lesson="Prefer replacement for this workload; retain old method only if later tests show a distinct strength";
 return a;
}
int main() {
 auto a=candidate();RetirementPolicy p{};p.require_storage_pressure=true;p.storage_pressure_threshold_bytes=1024u*1024u*500u;
 if(!evaluate_retirement(a,p).eligible())return 1;
 FakeStore s;auto r=retire_algorithm(a,p,s);
 if(r.status!=RetirementStatus::Retired||!s.persisted||!s.removed||r.reclaimed_bytes!=a.stored_bytes)return 2;
 s=FakeStore{};s.verify_ok=false;r=retire_algorithm(a,p,s);
 if(r.status!=RetirementStatus::LearningRecordUnverified||s.removed)return 3;
 s=FakeStore{};s.persist_ok=false;r=retire_algorithm(a,p,s);
 if(r.status!=RetirementStatus::LearningRecordFailed||s.removed)return 4;
 s=FakeStore{};s.remove_ok=false;r=retire_algorithm(a,p,s);
 if(r.status!=RetirementStatus::ArtifactRemovalFailed||!s.persisted||s.removed)return 5;
 a.pinned=true;if(evaluate_retirement(a,p).status!=RetirementStatus::BlockedPinned)return 6;
 a=candidate();a.fallback_value_demonstrated=true;
 if(evaluate_retirement(a,p).status!=RetirementStatus::Retain)return 7;
 a=candidate();a.lesson.clear();if(evaluate_retirement(a,p).status!=RetirementStatus::BlockedNoLesson)return 8;
 a=candidate();a.evidence=EvidenceState::Insufficient;
 if(evaluate_retirement(a,p).status!=RetirementStatus::BlockedEvidence)return 9;
 a=candidate();p.storage_pressure_threshold_bytes=a.stored_bytes;
 if(evaluate_retirement(a,p).status!=RetirementStatus::BlockedNoSpacePressure)return 10;
 std::puts("storage_retirement_tests: 10 checks passed");return 0;
}
