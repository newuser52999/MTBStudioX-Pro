#include "mtbx/hi/algorithm_retirement.hpp"
#include <cstdio>
using namespace mtbx::hi::patch09;
int main(){
 AlgorithmRecord r{};r.algorithm_id="old-denoiser";r.implementation_bytes=80u*1024u*1024u;r.compact_lesson_bytes=16u*1024u;r.storage_pressure=true;
 auto d=evaluate_retirement(r);
 if(d.action!=RetirementAction::BlockRemoval||d.block!=RetirementBlock::NoVerifiedReplacement)return 1;
 r.replacement_exists=true;r.replacement_validated=true;r.replacement_regression_free=true;r.evidence_sufficient=true;r.lesson_complete=true;
 d=evaluate_retirement(r);if(d.action!=RetirementAction::BlockRemoval||d.block!=RetirementBlock::LessonNotPersisted)return 2;
 r.lesson_persisted_and_hash_verified=true;d=evaluate_retirement(r);
 if(d.action!=RetirementAction::CompactLessonThenRemove||!d.preserve_compact_lesson||!d.preserve_rollback_pointer)return 3;
 if(d.estimated_bytes_reclaimed!=r.implementation_bytes-r.compact_lesson_bytes)return 4;
 r.active_dependency=true;d=evaluate_retirement(r);
 if(d.action!=RetirementAction::BlockRemoval||d.block!=RetirementBlock::ActiveDependency)return 5;
 r.active_dependency=false;r.useful_as_fallback=true;d=evaluate_retirement(r);
 if(d.action!=RetirementAction::KeepAlternative)return 6;
 std::puts("algorithm_retirement_tests: 6 checks passed");return 0;
}
