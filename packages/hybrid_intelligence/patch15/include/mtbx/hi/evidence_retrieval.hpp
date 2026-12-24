#pragma once
#include "mtbx/hi/learning_repository.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>
namespace mtbx::hi::patch15 {
enum class RetrievalStatus : std::uint8_t { Ok=0, InvalidQuery, RepositoryError };
struct Query {
    std::string workload_id;
    std::string algorithm_id;
    std::vector<patch12::ExperimentOutcome> outcomes;
    std::size_t max_results{100u};
};
struct Result {
    RetrievalStatus status{RetrievalStatus::Ok};
    std::vector<patch12::KnowledgeRecord> records;
    std::array<std::size_t, 10u> outcome_counts{};
    std::size_t total_matches{0u};
    bool truncated{false};
    std::string explanation;
};
[[nodiscard]] Result retrieve(const patch12::LearningRepository& repository, const Query& query);
} // namespace mtbx::hi::patch15
