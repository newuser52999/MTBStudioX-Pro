#include "mtbx/hi/contextual_learning_search.hpp"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <string_view>

namespace mtbx::hi::learning {
namespace {
bool contains_folded(std::string_view haystack,std::string_view needle) {
    if(needle.empty()) return true;
    const auto lower=[](unsigned char c) { return static_cast<char>(std::tolower(c)); };
    return std::search(haystack.begin(),haystack.end(),needle.begin(),needle.end(),
        [&](char a,char b) { return lower(static_cast<unsigned char>(a))==
                                   lower(static_cast<unsigned char>(b)); })!=haystack.end();
}
bool evidence_at_least(EvidenceKind actual,EvidenceKind minimum) {
    return static_cast<unsigned int>(actual)>=static_cast<unsigned int>(minimum);
}
}
ContextualLearningSearch::ContextualLearningSearch(const Bm25LearningIndex& index):index_(index) {}
std::string ContextualLearningSearch::compose_query(const TaskContext& context,
                                                     std::size_t max_characters) {
    std::string query;
    const std::string* fields[]={&context.task,&context.subsystem,&context.platform,
        &context.compiler,&context.constraints,&context.error_signature};
    for(const auto* field:fields) {
        if(field->empty()||query.size()>=max_characters) continue;
        const std::size_t separator=query.empty()?0u:1u;
        if(separator>max_characters-query.size()) break;
        query.push_back(' ');
        const std::size_t remaining=max_characters-query.size();
        query.append(field->substr(0,remaining));
    }
    return query;
}
ContextSearchResult ContextualLearningSearch::search(const TaskContext& context,
                                                       ContextSearchOptions options) const {
    if(options.max_results==0u||options.max_query_characters==0u||
       !std::isfinite(options.workload_boost)||!std::isfinite(options.environment_boost)||
       !std::isfinite(options.algorithm_boost)||options.workload_boost<0.0||
       options.environment_boost<0.0||options.algorithm_boost<0.0)
        return {false,"invalid contextual search limits or boosts",{}, {},0u};
    const std::string query=compose_query(context,options.max_query_characters);
    if(query.empty()) return {false,"task context produced an empty query",query,{},0u};
    Bm25Options bm25{};
    bm25.max_results=index_.records().size();
    const auto candidates=index_.search(query,bm25);
    std::vector<Bm25Hit> accepted;
    accepted.reserve(std::min(options.max_results,candidates.size()));
    std::size_t filtered=0u;
    for(auto hit:candidates) {
        if(hit.record_index>=index_.records().size()) { ++filtered; continue; }
        const auto& identified=index_.records()[hit.record_index];
        const auto& record=identified.record;
        if(options.require_verified_identity&&identified.identity_state!=IdentityState::VerifiedContentId) {
            ++filtered; continue;
        }
        if(options.filter_outcome&&record.outcome!=options.outcome) { ++filtered; continue; }
        if(options.filter_failure_class&&record.failure_class!=options.failure_class) { ++filtered; continue; }
        if(options.filter_evidence&&!evidence_at_least(record.evidence,options.minimum_evidence)) {
            ++filtered; continue;
        }
        if(!contains_folded(record.workload,options.required_workload)||
           !contains_folded(record.environment,options.required_environment)||
           !contains_folded(record.algorithm_name,options.required_algorithm)) {
            ++filtered; continue;
        }
        if(!options.required_workload.empty()) hit.score+=options.workload_boost;
        if(!options.required_environment.empty()) hit.score+=options.environment_boost;
        if(!options.required_algorithm.empty()) hit.score+=options.algorithm_boost;
        accepted.push_back(hit);
    }
    std::sort(accepted.begin(),accepted.end(),[](const Bm25Hit& a,const Bm25Hit& b) {
        if(a.score!=b.score) return a.score>b.score;
        return a.record_index<b.record_index;
    });
    if(accepted.size()>options.max_results) accepted.resize(options.max_results);
    return {true,"contextual evidence-filtered search completed",query,
            std::move(accepted),filtered};
}
} // namespace mtbx::hi::learning
