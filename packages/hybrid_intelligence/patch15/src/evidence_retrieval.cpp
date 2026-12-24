#include "mtbx/hi/evidence_retrieval.hpp"
#include <algorithm>
#include <utility>
namespace mtbx::hi::patch15 {
Result retrieve(const patch12::LearningRepository& repository, const Query& query) {
    Result result{};
    if (query.workload_id.empty() || query.workload_id.size() > 256u ||
        query.algorithm_id.size() > 256u || query.max_results == 0u ||
        query.max_results > 1000u) {
        result.status = RetrievalStatus::InvalidQuery;
        result.explanation = "workload is required; algorithm ID is bounded; result limit must be 1..1000";
        return result;
    }
    for (const auto outcome : query.outcomes) {
        if (static_cast<std::size_t>(outcome) >= result.outcome_counts.size()) {
            result.status = RetrievalStatus::InvalidQuery;
            result.explanation = "query contains an unknown experiment outcome";
            return result;
        }
    }
    const auto stored = repository.find_by_workload(query.workload_id);
    if (stored.status == patch12::RepositoryStatus::IoError ||
        stored.status == patch12::RepositoryStatus::LimitExceeded) {
        result.status = RetrievalStatus::RepositoryError;
        result.explanation = "learning repository could not be read within its configured limits";
        return result;
    }
    std::vector<patch12::KnowledgeRecord> matches;
    for (const auto& record : stored.records) {
        if (!query.algorithm_id.empty() && record.algorithm_id != query.algorithm_id) continue;
        if (!query.outcomes.empty() &&
            std::find(query.outcomes.begin(), query.outcomes.end(), record.outcome) == query.outcomes.end()) continue;
        const auto index = static_cast<std::size_t>(record.outcome);
        if (index >= result.outcome_counts.size()) continue;
        ++result.outcome_counts[index];
        matches.push_back(record);
    }
    std::sort(matches.begin(), matches.end(),
        [](const auto& lhs, const auto& rhs) {
            if (lhs.recorded_at_unix_ns != rhs.recorded_at_unix_ns)
                return lhs.recorded_at_unix_ns > rhs.recorded_at_unix_ns;
            return lhs.event_id < rhs.event_id;
        });
    result.total_matches = matches.size();
    result.truncated = result.total_matches > query.max_results;
    if (result.truncated) matches.resize(query.max_results);
    result.records = std::move(matches);
    result.explanation = stored.status == patch12::RepositoryStatus::CorruptRecord
        ? "matching records retrieved; corrupt lines were skipped and must be reviewed"
        : "workload-matched historical evidence; outcomes are not a universal algorithm ranking";
    return result;
}
} // namespace mtbx::hi::patch15
