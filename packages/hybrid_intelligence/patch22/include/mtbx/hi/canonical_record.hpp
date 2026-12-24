#pragma once
#include "mtbx/hi/learning_record.hpp"
#include <cstdint>
#include <string>
#include <vector>

namespace mtbx::hi::learning {
struct CanonicalRecordResult {
    bool valid{false};
    std::string reason;
    std::vector<std::uint8_t> bytes;
};
[[nodiscard]] CanonicalRecordResult canonical_record_bytes(const LearningRecord& record);
[[nodiscard]] Validation assign_content_id(LearningRecord& record);
[[nodiscard]] Validation verify_content_id(const LearningRecord& record);
} // namespace mtbx::hi::learning
