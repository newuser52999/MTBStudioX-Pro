#pragma once
#include <cstdint>
#include <string>
namespace mtbx::hi::patch09 {
enum class RetirementAction : std::uint8_t { Keep=0, KeepAlternative=1, CompactLessonThenRemove=2, BlockRemoval=3 };
enum class RetirementBlock : std::uint8_t { None=0, NoVerifiedReplacement=1, ReplacementNotValidated=2, LessonMissing=3, LessonNotPersisted=4, UniqueCapability=5, ActiveDependency=6, InsufficientEvidence=7 };
struct AlgorithmRecord {
 std::string algorithm_id; std::uint64_t implementation_bytes{0}, compact_lesson_bytes{0};
 bool replacement_exists{false}, replacement_validated{false}, replacement_regression_free{false};
 bool lesson_complete{false}, lesson_persisted_and_hash_verified{false};
 bool unique_capability{false}, active_dependency{false}, evidence_sufficient{false};
 bool useful_as_fallback{false}, storage_pressure{false};
};
struct RetirementDecision {
 RetirementAction action{RetirementAction::Keep}; RetirementBlock block{RetirementBlock::None};
 std::uint64_t estimated_bytes_reclaimed{0};
 bool preserve_compact_lesson{false}, preserve_rollback_pointer{false};
};
[[nodiscard]] RetirementDecision evaluate_retirement(const AlgorithmRecord&) noexcept;
} // namespace mtbx::hi::patch09
