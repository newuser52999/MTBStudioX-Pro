#pragma once
#include "mtbx/hi/identified_journal.hpp"
#include <cstddef>
#include <map>
#include <string>
#include <vector>

namespace mtbx::hi::learning {
struct Bm25Limits {
    std::size_t max_records{100000};
    std::size_t max_tokens_per_record{512};
    std::size_t max_token_length{64};
};
struct Bm25Options {
    std::size_t max_results{20};
    double k1{1.2};
    double b{0.75};
    double exact_phrase_boost{1.5};
    bool include_legacy_unverified{false};
};
struct Bm25Hit {
    std::size_t record_index{0};
    std::size_t matched_terms{0};
    double score{0.0};
    bool exact_phrase_match{false};
};
struct Bm25BuildResult {
    bool valid{false};
    std::string reason;
    std::size_t indexed_records{0};
    std::size_t skipped_legacy{0};
    std::size_t unique_terms{0};
};
class Bm25LearningIndex {
public:
    explicit Bm25LearningIndex(Bm25Limits limits = {});
    [[nodiscard]] Bm25BuildResult rebuild(const IdentifiedJournalReadResult& source,
                                           bool include_legacy_unverified = false);
    [[nodiscard]] std::vector<Bm25Hit> search(const std::string& query,
                                               Bm25Options options = {}) const;
    [[nodiscard]] const std::vector<IdentifiedRecord>& records() const noexcept;
private:
    Bm25Limits limits_;
    std::vector<IdentifiedRecord> records_;
    std::vector<std::size_t> document_lengths_;
    std::map<std::string,std::map<std::size_t,std::size_t>> term_frequencies_;
    double average_document_length_{0.0};
};
} // namespace mtbx::hi::learning
