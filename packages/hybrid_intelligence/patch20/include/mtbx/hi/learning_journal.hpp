#pragma once
#include "mtbx/hi/learning_record.hpp"
#include <cstdint>
#include <filesystem>
#include <vector>

namespace mtbx::hi::learning {
struct JournalReadResult {
    std::vector<LearningRecord> records;
    std::uintmax_t valid_bytes{0};
    bool clean_end{true};
};
class LearningJournal {
public:
    explicit LearningJournal(std::filesystem::path path);
    [[nodiscard]] Validation append(const LearningRecord& record);
    [[nodiscard]] JournalReadResult read_all() const;
private:
    std::filesystem::path path_;
};
} // namespace mtbx::hi::learning
