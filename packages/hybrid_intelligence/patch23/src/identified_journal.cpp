#include "mtbx/hi/identified_journal.hpp"
#include <algorithm>
#include <string>
#include <utility>

namespace mtbx::hi::learning {
IdentifiedLearningJournal::IdentifiedLearningJournal(std::filesystem::path path)
    :journal_(std::move(path)) {}
Validation IdentifiedLearningJournal::append(LearningRecord record) {
    const auto identity=assign_content_id(record);
    if(!identity.valid) return identity;
    const auto existing=journal_.read_all();
    if(!existing.clean_end) return {false,"journal has a damaged or incomplete tail; refusing append"};
    for(const auto& prior:existing.records) {
        if(prior.record_id==record.record_id) {
            const auto verified=verify_content_id(prior);
            if(verified.valid) return {false,"duplicate learning record already exists"};
        }
    }
    return journal_.append(record);
}
IdentifiedJournalReadResult IdentifiedLearningJournal::read_all() const {
    const auto raw=journal_.read_all();
    IdentifiedJournalReadResult result{};
    result.valid_bytes=raw.valid_bytes;
    result.clean_end=raw.clean_end;
    result.records.reserve(raw.records.size());
    for(const auto& record:raw.records) {
        const auto identity=verify_content_id(record);
        if(identity.valid) {
            result.records.push_back({record,IdentityState::VerifiedContentId});
            ++result.verified_count;
        } else {
            const bool digest_shaped=record.record_id.size()==64u &&
                std::all_of(record.record_id.begin(),record.record_id.end(),[](char ch){
                    return (ch>='0'&&ch<='9')||(ch>='a'&&ch<='f');
                });
            result.records.push_back({record,IdentityState::LegacyUnverified});
            ++result.legacy_count;
            if(digest_shaped) ++result.invalid_identity_count;
        }
    }
    return result;
}
} // namespace mtbx::hi::learning
