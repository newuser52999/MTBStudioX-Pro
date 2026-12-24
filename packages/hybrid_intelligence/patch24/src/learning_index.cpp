#include "mtbx/hi/learning_index.hpp"
#include <algorithm>
#include <cctype>
#include <map>
#include <string_view>
#include <utility>

namespace mtbx::hi::learning {
namespace {
std::vector<std::string> tokenize(std::string_view text, std::size_t max_token_length,
                                  std::size_t max_tokens) {
    std::vector<std::string> result;
    std::string token;
    auto flush=[&]() {
        if(!token.empty()) {
            if(token.size()<=max_token_length) result.push_back(token);
            token.clear();
        }
    };
    for(const char raw:text) {
        const auto byte=static_cast<unsigned char>(raw);
        const char ch=static_cast<char>(byte);
        if((ch>='a'&&ch<='z')||(ch>='A'&&ch<='Z')||(ch>='0'&&ch<='9')||ch=='_') {
            token.push_back((ch>='A'&&ch<='Z')?static_cast<char>(ch-'A'+'a'):ch);
        } else {
            flush();
            if(result.size()>=max_tokens) break;
        }
    }
    if(result.size()<max_tokens) flush();
    if(result.size()>max_tokens) result.resize(max_tokens);
    std::sort(result.begin(),result.end());
    result.erase(std::unique(result.begin(),result.end()),result.end());
    return result;
}
std::string searchable_text(const LearningRecord& r) {
    std::string text;
    const std::string* fields[]={&r.algorithm_name,&r.algorithm_version,&r.workload,
        &r.environment,&r.expected_result,&r.observed_result,&r.root_cause,
        &r.useful_lesson,&r.limitations,&r.measurement.metric};
    for(const auto* field:fields) {
        text.append(*field);
        text.push_back(' ');
    }
    return text;
}
}
LearningIndex::LearningIndex(IndexLimits limits):limits_(limits) {}
IndexBuildResult LearningIndex::rebuild(const IdentifiedJournalReadResult& source,
                                         bool include_legacy_unverified) {
    if(limits_.max_records==0u||limits_.max_tokens_per_record==0u||limits_.max_token_length==0u)
        return {false,"index limits must be nonzero",0u,0u,0u};
    if(source.records.size()>limits_.max_records)
        return {false,"source exceeds configured record bound",0u,0u,0u};
    std::vector<IdentifiedRecord> next_records;
    std::map<std::string,std::vector<std::size_t>> next_postings;
    next_records.reserve(source.records.size());
    std::size_t skipped=0;
    for(const auto& item:source.records) {
        if(item.identity_state!=IdentityState::VerifiedContentId&&!include_legacy_unverified) {
            ++skipped;
            continue;
        }
        const std::size_t index=next_records.size();
        next_records.push_back(item);
        const auto tokens=tokenize(searchable_text(item.record),limits_.max_token_length,
                                   limits_.max_tokens_per_record);
        for(const auto& token:tokens) next_postings[token].push_back(index);
    }
    records_.swap(next_records);
    postings_.swap(next_postings);
    return {true,"index built",records_.size(),skipped,postings_.size()};
}
std::vector<SearchHit> LearningIndex::search(const std::string& query,SearchOptions options) const {
    if(options.max_results==0u) return {};
    const auto terms=tokenize(query,limits_.max_token_length,limits_.max_tokens_per_record);
    if(terms.empty()) return {};
    std::map<std::size_t,SearchHit> scores;
    for(const auto& term:terms) {
        const auto found=postings_.find(term);
        if(found==postings_.end()) continue;
        for(const auto index:found->second) {
            auto& hit=scores[index];
            hit.record_index=index;
            ++hit.matched_terms;
            ++hit.score;
        }
    }
    std::vector<SearchHit> hits;
    hits.reserve(scores.size());
    for(const auto& entry:scores) hits.push_back(entry.second);
    std::sort(hits.begin(),hits.end(),[](const SearchHit& a,const SearchHit& b){
        if(a.score!=b.score) return a.score>b.score;
        return a.record_index<b.record_index;
    });
    if(hits.size()>options.max_results) hits.resize(options.max_results);
    return hits;
}
const std::vector<IdentifiedRecord>& LearningIndex::records() const noexcept { return records_; }
} // namespace mtbx::hi::learning
