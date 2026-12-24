#include "mtbx/hi/bm25_learning_index.hpp"
#include <algorithm>
#include <cmath>
#include <map>
#include <string_view>
#include <utility>

namespace mtbx::hi::learning {
namespace {
std::vector<std::string> tokenize(std::string_view text,std::size_t max_length,
                                  std::size_t max_tokens) {
    std::vector<std::string> out;
    std::string token;
    auto flush=[&]() {
        if(!token.empty()) {
            if(token.size()<=max_length) out.push_back(token);
            token.clear();
        }
    };
    for(const char raw:text) {
        const auto byte=static_cast<unsigned char>(raw);
        const char ch=static_cast<char>(byte);
        const bool word=(ch>='a'&&ch<='z')||(ch>='A'&&ch<='Z')||
                        (ch>='0'&&ch<='9')||ch=='_';
        if(word) token.push_back((ch>='A'&&ch<='Z')?static_cast<char>(ch-'A'+'a'):ch);
        else {
            flush();
            if(out.size()>=max_tokens) break;
        }
    }
    if(out.size()<max_tokens) flush();
    if(out.size()>max_tokens) out.resize(max_tokens);
    return out;
}
std::string searchable_text(const LearningRecord& r) {
    std::string text;
    const std::string* fields[]={&r.algorithm_name,&r.algorithm_version,&r.workload,
        &r.environment,&r.expected_result,&r.observed_result,&r.root_cause,
        &r.useful_lesson,&r.limitations,&r.measurement.metric};
    for(const auto* field:fields) { text.append(*field); text.push_back(' '); }
    return text;
}
}
Bm25LearningIndex::Bm25LearningIndex(Bm25Limits limits):limits_(limits) {}
Bm25BuildResult Bm25LearningIndex::rebuild(const IdentifiedJournalReadResult& source,
                                            bool include_legacy_unverified) {
    if(limits_.max_records==0u||limits_.max_tokens_per_record==0u||limits_.max_token_length==0u)
        return {false,"index limits must be nonzero",0u,0u,0u};
    if(source.records.size()>limits_.max_records)
        return {false,"source exceeds configured record bound",0u,0u,0u};
    std::vector<IdentifiedRecord> next_records;
    std::vector<std::size_t> next_lengths;
    std::map<std::string,std::map<std::size_t,std::size_t>> next_tf;
    next_records.reserve(source.records.size());
    next_lengths.reserve(source.records.size());
    std::size_t skipped=0u;
    std::size_t total_length=0u;
    for(const auto& item:source.records) {
        if(item.identity_state!=IdentityState::VerifiedContentId&&!include_legacy_unverified) {
            ++skipped;
            continue;
        }
        const auto tokens=tokenize(searchable_text(item.record),limits_.max_token_length,
                                   limits_.max_tokens_per_record);
        const std::size_t doc=next_records.size();
        next_records.push_back(item);
        next_lengths.push_back(tokens.size());
        total_length+=tokens.size();
        for(const auto& token:tokens) ++next_tf[token][doc];
    }
    const double average=next_lengths.empty()?0.0:
        static_cast<double>(total_length)/static_cast<double>(next_lengths.size());
    records_.swap(next_records);
    document_lengths_.swap(next_lengths);
    term_frequencies_.swap(next_tf);
    average_document_length_=average;
    return {true,"BM25 index built",records_.size(),skipped,term_frequencies_.size()};
}
std::vector<Bm25Hit> Bm25LearningIndex::search(const std::string& query,Bm25Options options) const {
    if(options.max_results==0u||records_.empty()||
       !std::isfinite(options.k1)||!std::isfinite(options.b)||
       !std::isfinite(options.exact_phrase_boost)||options.k1<=0.0||
       options.b<0.0||options.b>1.0||options.exact_phrase_boost<0.0||
       average_document_length_<=0.0) return {};
    const auto terms=tokenize(query,limits_.max_token_length,limits_.max_tokens_per_record);
    if(terms.empty()) return {};
    std::map<std::size_t,Bm25Hit> hits;
    const double count=static_cast<double>(records_.size());
    for(const auto& term:terms) {
        const auto found=term_frequencies_.find(term);
        if(found==term_frequencies_.end()) continue;
        const double df=static_cast<double>(found->second.size());
        const double idf=std::log(1.0+(count-df+0.5)/(df+0.5));
        for(const auto& posting:found->second) {
            const std::size_t doc=posting.first;
            const double tf=static_cast<double>(posting.second);
            const double length=static_cast<double>(document_lengths_[doc]);
            const double norm=options.k1*(1.0-options.b+options.b*length/average_document_length_);
            const double contribution=idf*(tf*(options.k1+1.0))/(tf+norm);
            auto& hit=hits[doc];
            hit.record_index=doc;
            ++hit.matched_terms;
            hit.score+=contribution;
        }
    }
    const std::string normalized_query=[&]() {
        std::string value;
        for(const auto& term:terms) { if(!value.empty()) value.push_back(' '); value+=term; }
        return value;
    }();
    if(terms.size()>1u&&options.exact_phrase_boost>0.0) {
        for(auto& entry:hits) {
            const auto text=tokenize(searchable_text(records_[entry.first].record),
                                     limits_.max_token_length,limits_.max_tokens_per_record);
            std::string normalized;
            for(const auto& token:text) { if(!normalized.empty()) normalized.push_back(' '); normalized+=token; }
            if(normalized.find(normalized_query)!=std::string::npos) {
                entry.second.exact_phrase_match=true;
                entry.second.score+=options.exact_phrase_boost;
            }
        }
    }
    std::vector<Bm25Hit> result;
    result.reserve(hits.size());
    for(const auto& entry:hits) result.push_back(entry.second);
    std::sort(result.begin(),result.end(),[](const Bm25Hit& a,const Bm25Hit& b) {
        if(a.score!=b.score) return a.score>b.score;
        return a.record_index<b.record_index;
    });
    if(result.size()>options.max_results) result.resize(options.max_results);
    return result;
}
const std::vector<IdentifiedRecord>& Bm25LearningIndex::records() const noexcept { return records_; }
} // namespace mtbx::hi::learning
