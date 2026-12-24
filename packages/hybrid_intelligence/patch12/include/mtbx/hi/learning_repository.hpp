#pragma once
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <mutex>
#include <string>
#include <utility>
#include <vector>
namespace mtbx::hi::patch12 {
enum class ExperimentOutcome : std::uint8_t { Improved=0, NoImprovement, Regression, Unstable, MemoryExceeded, RejectedLicense, RejectedProvenance, FailedBuild, FailedRuntime, Cancelled };
struct KnowledgeRecord {
 std::string event_id, algorithm_id, algorithm_version, workload_id;
 std::string source_ref, evidence_digest, license_id, lesson, failure_reason;
 ExperimentOutcome outcome{ExperimentOutcome::NoImprovement};
 double baseline_score{0.0}, candidate_score{0.0}, stability_score{0.0};
 std::uint64_t memory_bytes{0}, recorded_at_unix_ns{0};
};
enum class RepositoryStatus : std::uint8_t { Ok=0, InvalidRecord, IoError, CorruptRecord, LimitExceeded, DuplicateEvent };
struct ReadResult { RepositoryStatus status{RepositoryStatus::Ok}; std::vector<KnowledgeRecord> records; std::size_t rejected_lines{0}; };
class LearningRepository final {
public:
 static constexpr std::uint32_t kSchemaVersion=1u;
 static constexpr std::size_t kMaxRecordBytes=16384u, kMaxRecordsPerRead=100000u;
 explicit LearningRepository(std::filesystem::path path) : path_(std::move(path)) {}
 [[nodiscard]] RepositoryStatus append(const KnowledgeRecord& record);
 [[nodiscard]] ReadResult read_all(std::size_t limit=kMaxRecordsPerRead) const;
 [[nodiscard]] ReadResult find_by_workload(const std::string& workload_id,std::size_t limit=kMaxRecordsPerRead) const;
 [[nodiscard]] const std::filesystem::path& path() const noexcept { return path_; }
private:
 [[nodiscard]] static bool valid(const KnowledgeRecord&) noexcept;
 [[nodiscard]] static std::string encode(const KnowledgeRecord&);
 [[nodiscard]] static bool decode(const std::string&,KnowledgeRecord&);
 std::filesystem::path path_;
 mutable std::mutex mutex_;
};
} // namespace mtbx::hi::patch12
