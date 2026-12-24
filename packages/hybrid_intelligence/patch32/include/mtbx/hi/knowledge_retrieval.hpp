#pragma once
#include <cstdint>
#include <string>
#include <vector>
namespace mtbx::hi::knowledge {
enum class Kind : std::uint8_t { Formula, Algorithm, SourceReference, Benchmark, FailureLesson, DesignDecision };
enum class Trust : std::uint8_t { Unverified, Reviewed, Verified };
enum class LicenseState : std::uint8_t { Unknown, Approved, Restricted, Incompatible };
struct Entry {
 std::string id;
 Kind kind{Kind::Algorithm};
 Trust trust{Trust::Unverified};
 LicenseState license{LicenseState::Unknown};
 std::string title;
 std::string summary;
 std::string content;
 std::vector<std::string> tags;
 std::string evidence_ref;
 std::string source_ref;
 std::string replacement_id;
 bool correctness_passed{false};
 bool retired{false};
};
struct Query {
 std::string text;
 std::vector<std::string> tags;
 std::uint32_t max_results{10};
 bool require_reviewed{false};
 bool require_verified{false};
 bool require_approved_license{false};
 bool require_correctness{false};
 bool include_retired{false};
};
struct Hit {
 std::size_t entry_index{0};
 double score{0.0};
};
struct SearchResult {
 std::vector<Hit> hits;
 std::uint32_t filtered_count{0};
};
[[nodiscard]] bool valid(const Entry&) noexcept;
[[nodiscard]] SearchResult search(const std::vector<Entry>&,const Query&);
} // namespace mtbx::hi::knowledge
