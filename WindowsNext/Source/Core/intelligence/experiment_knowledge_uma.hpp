#pragma once
// Opt-in admission for the existing disposable knowledge index. The V9C
// shared manager remains the sole authoritative reservation ledger.
#if defined(_WIN32)
#include "experiment_knowledge_index.hpp"
#include "../mtb_uma_memory_manager.hpp"

#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <string>
#include <vector>

namespace mtb::ai::v2::learning {

struct KnowledgeUmaBudget final {
    std::size_t maximum_records;
    std::size_t maximum_payload_bytes;
    std::uint64_t reservation_bytes;
    std::uint64_t maximum_file_bytes;
    std::size_t maximum_query_results = 0; // Explicit policy required.
};

// Owner serializes rebuild/retrieve/clear, and the shared manager must outlive
// this object. No other owner may release its pinned ticket. The caller must
// estimate reservation_bytes for retained index AND peak rebuild scratch;
// decoded payload is bounded separately, not an allocator/physical RAM cap.
// Caller-owned input records and returned query buffers are separate budgets.
// The per-query result count is capped, but caller-retained results are not
// charged to this reservation. This is not an allocator byte cap.
class UmaAdmittedExperimentKnowledgeIndex final {
public:
    UmaAdmittedExperimentKnowledgeIndex(memory::MtbUmaMemoryManager& manager,
        KnowledgeUmaBudget budget)
        : manager_(manager), budget_(budget),
          index_(budget.maximum_records, budget.maximum_payload_bytes) {}

    UmaAdmittedExperimentKnowledgeIndex(const UmaAdmittedExperimentKnowledgeIndex&) = delete;
    UmaAdmittedExperimentKnowledgeIndex& operator=(const UmaAdmittedExperimentKnowledgeIndex&) = delete;
    UmaAdmittedExperimentKnowledgeIndex(UmaAdmittedExperimentKnowledgeIndex&&) = delete;
    UmaAdmittedExperimentKnowledgeIndex& operator=(UmaAdmittedExperimentKnowledgeIndex&&) = delete;

    ~UmaAdmittedExperimentKnowledgeIndex() noexcept {
        // Explicit clear() allows the caller to handle release failure. This
        // fallback cannot report errors; a valid owner/ticket releases normally.
        try { (void)clear(); } catch (...) {}
    }

    KnowledgeIndexBuildResult rebuild(const std::vector<ExperimentFinding>& records) {
        return admit_and_build([&] { return index_.rebuild(records); });
    }

    KnowledgeIndexBuildResult rebuild_from_ledger(const std::wstring& ledger_path) {
        return admit_and_build([&] {
            return index_.rebuild_from_ledger(ledger_path, budget_.maximum_file_bytes);
        });
    }

    IndexedRetrievalResult retrieve(const KnowledgeQuery& query) const {
        if (query.max_results > budget_.maximum_query_results) {
            IndexedRetrievalResult result;
            result.index_ready = index_.ready();
            result.total_indexed_records = index_.size();
            result.detail = "knowledge query exceeds configured result limit";
            return result;
        }
        return index_.retrieve(query);
    }

    bool ready() const noexcept { return index_.ready(); }
    std::size_t size() const noexcept { return index_.size(); }
    bool has_reservation() const noexcept { return ticket_.has_value(); }

    [[nodiscard]] bool clear() {
        // Physical buffers must be retired before their accounting ticket.
        index_.clear();
        if (!ticket_) return true;
        if (!manager_.release_allocation(ticket_->id, ticket_->serial)) return false;
        ticket_.reset();
        return true;
    }

private:
    bool valid_budget() const noexcept {
        return budget_.maximum_records > 0 && budget_.maximum_payload_bytes > 0 &&
            budget_.maximum_payload_bytes != (std::numeric_limits<std::size_t>::max)() &&
            budget_.maximum_file_bytes > 0 &&
            budget_.maximum_query_results > 0 &&
            budget_.maximum_query_results <= budget_.maximum_records &&
            budget_.reservation_bytes > budget_.maximum_payload_bytes;
    }

    template<class Build>
    KnowledgeIndexBuildResult admit_and_build(Build&& build) {
        // Match existing index semantics: a failed replacement does not serve
        // stale knowledge. Never reserve another ticket after a release error.
        if (!clear()) return {false, ERROR_INVALID_DATA,
            "previous knowledge UMA reservation could not be released", 0, 0, 0};
        if (!valid_budget()) return {false, ERROR_INVALID_DATA,
            "invalid knowledge UMA reservation policy", 0, 0, 0};
        auto reserved = manager_.reserve_allocation("experiment-knowledge-index",
            memory::UmaDomain::CpuHost, memory::EvictionPriority::CriticalPinned,
            budget_.reservation_bytes);
        if (!reserved) return {false, ERROR_NOT_ENOUGH_MEMORY,
            "shared UMA admission refused knowledge index", 0, 0, 0};
        ticket_ = reserved.value();
        try {
            auto result = build();
            if (!result.success && !clear()) {
                result.detail += "; knowledge UMA release failed";
            }
            return result;
        } catch (...) {
            // Do not hide the original exception or publish a partial index.
            try { (void)clear(); } catch (...) {}
            throw;
        }
    }

    memory::MtbUmaMemoryManager& manager_;
    KnowledgeUmaBudget budget_;
    ExperimentKnowledgeIndex index_;
    std::optional<memory::UmaAllocationIdentity> ticket_;
};

} // namespace mtb::ai::v2::learning
#endif // _WIN32
