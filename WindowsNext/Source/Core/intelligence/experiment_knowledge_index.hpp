#pragma once
// Rebuildable in-memory inverted index over the authoritative JSONL ledger.
// The index is a disposable acceleration structure, never the source of truth.
#if defined(_WIN32)
#include "experiment_knowledge_retriever.hpp"

#include <cstddef>
#include <iterator>
#include <new>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace mtb::ai::v2::learning {

struct KnowledgeIndexBuildResult final {
    bool success = false;
    DWORD ledger_error = ERROR_SUCCESS;
    std::string detail;
    std::size_t indexed_records = 0;
    std::size_t rejected_invalid = 0;
    std::size_t duplicate_ids = 0;
};

struct IndexedRetrievalResult final {
    RetrievalResult retrieval;
    std::size_t candidate_records_examined = 0;
    std::size_t total_indexed_records = 0;
    bool index_ready = false;
    std::string detail;
};

class ExperimentKnowledgeIndex final {
public:
    explicit ExperimentKnowledgeIndex(std::size_t maximum_records = 1000000)
        : maximum_records_(maximum_records) {}

    KnowledgeIndexBuildResult rebuild_from_ledger(
        const std::wstring& ledger_path,
        std::uint64_t maximum_file_bytes = 256ull * 1024ull * 1024ull) {
        // Drop the previous snapshot before allocating the next ledger.
        clear();
        ExperimentLedgerReader reader(ledger_path, maximum_file_bytes,
            1024u * 1024u, maximum_records_);
        LedgerLoadResult loaded = reader.load();
        if (!loaded.success) {
            return {false, loaded.win32_error, loaded.detail, 0, 0, 0};
        }
        // The loader owns these records, so transfer their strings into the index.
        return rebuild_range(std::make_move_iterator(loaded.records.begin()),
            std::make_move_iterator(loaded.records.end()), loaded.records.size());
    }

    KnowledgeIndexBuildResult rebuild(
        const std::vector<ExperimentFinding>& source_records) {
        return rebuild_range(source_records.begin(), source_records.end(), source_records.size());
    }

    IndexedRetrievalResult retrieve(const KnowledgeQuery& query) const {
        IndexedRetrievalResult result;
        result.total_indexed_records = records_.size();
        result.index_ready = ready_;
        if (!ready_) {
            result.detail = "knowledge index has not been built";
            return result;
        }
        if (query.task_class.empty() || query.max_results == 0) {
            result.detail = "empty task query or zero result limit";
            return result;
        }
        const auto bucket = task_index_.find(query.task_class);
        if (bucket == task_index_.end()) {
            result.detail = "no indexed records for requested task class";
            return result;
        }

        std::vector<ExperimentFinding> candidates;
        std::vector<std::size_t> original_indices;
        candidates.reserve(bucket->second.size());
        original_indices.reserve(bucket->second.size());
        for (const std::size_t index : bucket->second) {
            if (index >= records_.size()) continue;
            const auto& record = records_[index];
            if (!query.allow_cross_studio &&
                record.studio != query.requesting_studio &&
                record.studio != Studio::Shared) continue;
            candidates.push_back(record);
            original_indices.push_back(index);
        }
        result.candidate_records_examined = candidates.size();
        result.retrieval = retrieve_experiment_knowledge(candidates, query);
        for (auto& ranked : result.retrieval.findings) {
            if (ranked.source_index < original_indices.size())
                ranked.source_index = original_indices[ranked.source_index];
        }
        result.detail = "indexed task bucket searched; source indices refer to the rebuilt ledger snapshot";
        return result;
    }

    void clear() noexcept {
        std::vector<ExperimentFinding>().swap(records_);
        task_index_.clear();
        algorithm_index_.clear();
        studio_index_.clear();
        rejected_invalid_ = 0;
        duplicate_ids_ = 0;
        ready_ = false;
    }

    bool ready() const noexcept { return ready_; }
    std::size_t size() const noexcept { return records_.size(); }
    std::size_t rejected_invalid() const noexcept { return rejected_invalid_; }
    std::size_t duplicate_ids() const noexcept { return duplicate_ids_; }

private:
    template<class Iterator>
    KnowledgeIndexBuildResult rebuild_range(Iterator first, Iterator last, std::size_t count) {
        clear();
        if (count > maximum_records_) {
            return {false, ERROR_FILE_TOO_LARGE,
                "record count exceeds configured knowledge-index limit", 0, 0, 0};
        }
        try {
            std::unordered_set<std::string> ids;
            records_.reserve(count);
            for (auto it = first; it != last; ++it) {
                const auto& record = *it;
                std::string reason;
                if (!validate_finding(record, reason)) {
                    ++rejected_invalid_;
                    continue;
                }
                if (!ids.insert(record.record_id).second) {
                    ++duplicate_ids_;
                    continue;
                }
                const std::size_t index = records_.size();
                records_.push_back(*it);
                const auto& stored = records_.back();
                task_index_[stored.task_class].push_back(index);
                algorithm_index_[stored.algorithm_id].push_back(index);
                studio_index_[static_cast<unsigned>(stored.studio)].push_back(index);
            }
            KnowledgeIndexBuildResult result{true, ERROR_SUCCESS,
                "knowledge index rebuilt from validated records",
                records_.size(), rejected_invalid_, duplicate_ids_};
            ready_ = true;
            return result;
        } catch (const std::bad_alloc&) {
            clear();
            return {false, ERROR_NOT_ENOUGH_MEMORY, "allocate knowledge index", 0, 0, 0};
        } catch (const std::length_error&) {
            clear();
            return {false, ERROR_NOT_ENOUGH_MEMORY, "knowledge index exceeds container limit", 0, 0, 0};
        }
    }

    std::size_t maximum_records_;
    std::vector<ExperimentFinding> records_;
    std::unordered_map<std::string, std::vector<std::size_t>> task_index_;
    // Retained for future multi-key queries and diagnostics.
    std::unordered_map<std::string, std::vector<std::size_t>> algorithm_index_;
    std::unordered_map<unsigned, std::vector<std::size_t>> studio_index_;
    std::size_t rejected_invalid_ = 0;
    std::size_t duplicate_ids_ = 0;
    bool ready_ = false;
};

} // namespace mtb::ai::v2::learning
#endif // _WIN32
