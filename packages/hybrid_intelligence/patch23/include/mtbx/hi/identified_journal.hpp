#pragma once
#include "mtbx/hi/canonical_record.hpp"
#include "mtbx/hi/learning_journal.hpp"
#include <filesystem>
#include <string>
#include <vector>

namespace mtbx::hi::learning {
enum class IdentityState : std::uint8_t { VerifiedContentId=0, LegacyUnverified };
struct IdentifiedRecord {
    LearningRecord record;
    IdentityState identity_state{IdentityState::LegacyUnverified};
};
struct IdentifiedJournalReadResult {
    std::vector<IdentifiedRecord> records;
    std::uintmax_t valid_bytes{0};
    bool clean_end{true};
    std::size_t verified_count{0};
    std::size_t legacy_count{0};
    std::size_t invalid_identity_count{0};
};
class IdentifiedLearningJournal {
public:
    explicit IdentifiedLearningJournal(std::filesystem::path path);
    [[nodiscard]] Validation append(LearningRecord record);
    [[nodiscard]] IdentifiedJournalReadResult read_all() const;
private:
    LearningJournal journal_;
};
} // namespace mtbx::hi::learning
