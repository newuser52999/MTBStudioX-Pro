#pragma once
#include "mtbx/hi/algorithm_discovery.hpp"
#include "mtbx/hi/learning_repository.hpp"
#include <cstdint>
#include <string>
namespace mtbx::hi::patch12 {
[[nodiscard]] RepositoryStatus append_discovery_evaluation(
    LearningRepository& repository,
    const patch11::Candidate& candidate,
    const patch11::Evaluation& evaluation,
    const std::string& event_id,
    std::uint64_t recorded_at_unix_ns);
} // namespace mtbx::hi::patch12
