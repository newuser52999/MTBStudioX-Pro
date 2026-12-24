#include "mtbx/hi/algorithm_retirement.hpp"
namespace mtbx::hi::patch09 {
RetirementDecision evaluate_retirement(const AlgorithmRecord& r) noexcept {
 RetirementDecision d{};
 if(r.algorithm_id.empty()||r.implementation_bytes==0u){d.action=RetirementAction::BlockRemoval;d.block=RetirementBlock::InsufficientEvidence;return d;}
 if(r.active_dependency){d.action=RetirementAction::BlockRemoval;d.block=RetirementBlock::ActiveDependency;return d;}
 if(r.unique_capability){d.action=RetirementAction::Keep;d.block=RetirementBlock::UniqueCapability;return d;}
 if(r.useful_as_fallback){d.action=RetirementAction::KeepAlternative;return d;}
 if(!r.storage_pressure){d.action=RetirementAction::Keep;return d;}
 if(!r.replacement_exists){d.action=RetirementAction::BlockRemoval;d.block=RetirementBlock::NoVerifiedReplacement;return d;}
 if(!r.replacement_validated||!r.replacement_regression_free){d.action=RetirementAction::BlockRemoval;d.block=RetirementBlock::ReplacementNotValidated;return d;}
 if(!r.evidence_sufficient){d.action=RetirementAction::BlockRemoval;d.block=RetirementBlock::InsufficientEvidence;return d;}
 if(!r.lesson_complete){d.action=RetirementAction::BlockRemoval;d.block=RetirementBlock::LessonMissing;return d;}
 if(!r.lesson_persisted_and_hash_verified){d.action=RetirementAction::BlockRemoval;d.block=RetirementBlock::LessonNotPersisted;return d;}
 d.action=RetirementAction::CompactLessonThenRemove;d.preserve_compact_lesson=true;d.preserve_rollback_pointer=true;
 d.estimated_bytes_reclaimed=r.implementation_bytes>r.compact_lesson_bytes?r.implementation_bytes-r.compact_lesson_bytes:0u;
 return d;
}
} // namespace mtbx::hi::patch09
