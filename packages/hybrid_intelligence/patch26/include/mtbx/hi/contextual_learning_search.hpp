#pragma once
#include "mtbx/hi/bm25_learning_index.hpp"
#include <cstddef>
#include <string>
#include <vector>

namespace mtbx::hi::learning {
struct TaskContext {
    std::string task;
    std::string subsystem;
    std::string platform;
    std::string compiler;
    std::string constraints;
    std::string error_signature;
};
struct ContextSearchOptions {
    std::size_t max_results{20};
    std::size_t max_query_characters{4096};
    bool require_verified_identity{true};
    bool filter_outcome{false};
    Outcome outcome{Outcome::Unknown};
    bool filter_failure_class{false};
    FailureClass failure_class{FailureClass::None};
    bool filter_evidence{false};
    EvidenceKind minimum_evidence{EvidenceKind::Observation};
    std::string required_workload;
    std::string required_environment;
    std::string required_algorithm;
    double workload_boost{0.35};
    double environment_boost{0.25};
    double algorithm_boost{0.25};
};
struct ContextSearchResult {
    bool valid{false};
    std::string reason;
    std::string composed_query;
    std::vector<Bm25Hit> hits;
    std::size_t filtered_records{0};
};
class ContextualLearningSearch {
public:
    explicit ContextualLearningSearch(const Bm25LearningIndex& index);
    [[nodiscard]] ContextSearchResult search(const TaskContext& context,
                                              ContextSearchOptions options = {}) const;
    [[nodiscard]] static std::string compose_query(const TaskContext& context,
                                                    std::size_t max_characters = 4096);
private:
    const Bm25LearningIndex& index_;
};
} // namespace mtbx::hi::learning
