#pragma once
#include "mtbx/hi/identified_journal.hpp"
#include <cstddef>
#include <map>
#include <string>
#include <vector>

namespace mtbx::hi::learning {
struct IndexLimits {
    std::size_t max_records{100000};
    std::size_t max_tokens_per_record{256};
    std::size_t max_token_length{64};
};
struct SearchOptions {
    std::size_t max_results{20};
    bool include_legacy_unverified{false};
};
struct SearchHit {
    std::size_t record_index{0};
    std::size_t matched_terms{0};
    std::size_t score{0};
};
struct IndexBuildResult {
    bool valid{false};
    std::string reason;
    std::size_t indexed_records{0};
    std::size_t skipped_legacy{0};
    std::size_t unique_terms{0};
};
class LearningIndex {
public:
    explicit LearningIndex(IndexLimits limits = {});
    [[nodiscard]] IndexBuildResult rebuild(const IdentifiedJournalReadResult& source,
                                            bool include_legacy_unverified = false);
    [[nodiscard]] std::vector<SearchHit> search(const std::string& query,
                                                 SearchOptions options = {}) const;
    [[nodiscard]] const std::vector<IdentifiedRecord>& records() const noexcept;
private:
    IndexLimits limits_;
    std::vector<IdentifiedRecord> records_;
    std::map<std::string, std::vector<std::size_t>> postings_;
};
} // namespace mtbx::hi::learning
