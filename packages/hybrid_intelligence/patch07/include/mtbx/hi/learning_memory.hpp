// MTBSTUDIOX PRO | Hybrid Intelligence | P2 Patch 07
// Append-only learning memory. No external dependencies; C++20.
#pragma once
#include <cstdint>
#include <string>
#include <vector>
namespace mtbx::hi::patch07 {
enum class ModelUse : std::uint8_t { None=0, RetrievalCandidate=1, TrainingCandidate=2 };
struct LearningRecord {
    std::string record_id;
    std::string domain;
    std::string subject_id;
    std::string observation;
    std::string hypothesis;
    std::string reason_for_outcome;
    std::string generalizable_lesson;
    std::string evidence_reference; // Hash, test report ID, benchmark ID; never raw private user data.
    std::string evaluator_version;
    double baseline_quality{0.0};
    double candidate_quality{0.0};
    double baseline_latency_ms{0.0};
    double candidate_latency_ms{0.0};
    bool evidence_verified{false};
    bool lesson_reviewed{false};
    bool privacy_reviewed{false};
    ModelUse model_use{ModelUse::None};
};
struct LoadResult {
    std::vector<LearningRecord> records;
    std::uint64_t valid_records{0};
    std::uint64_t rejected_records{0};
    bool truncated_tail{false};
};
[[nodiscard]] bool valid_record(const LearningRecord&) noexcept;
// Appends one checksummed record; existing records are never rewritten.
[[nodiscard]] bool append_record(const std::string& path,const LearningRecord& record) noexcept;
// Loads valid records and ignores corrupt/truncated tail records without modifying the file.
[[nodiscard]] LoadResult load_records(const std::string& path) noexcept;
// Only reviewed, privacy-cleared and evidence-verified records enter model datasets.
[[nodiscard]] std::vector<LearningRecord> curated_model_records(const LoadResult& loaded);
} // namespace mtbx::hi::patch07
