#include "mtbx/hi/contextual_learning_search.hpp"
#include <iostream>
#include <string>
using namespace mtbx::hi::learning;
namespace {
IdentifiedRecord make_record(std::string id,std::string name,std::string workload,
                             std::string environment,Outcome outcome,EvidenceKind evidence,
                             IdentityState identity) {
    LearningRecord r{};
    r.record_id=std::move(id); r.algorithm_name=std::move(name); r.algorithm_version="1";
    r.source_commit_or_hash="sha256:test"; r.workload=std::move(workload);
    r.environment=std::move(environment); r.expected_result="correct bounded result";
    r.observed_result="correct bounded result"; r.useful_lesson="retain measured fallback lesson";
    r.licence="MIT"; r.author_or_source="unit test"; r.outcome=outcome;
    r.evidence=evidence; r.failure_class=outcome==Outcome::Failure?FailureClass::Performance:FailureClass::None;
    return {r,identity};
}
}
int main() {
    IdentifiedJournalReadResult source{};
    source.records.push_back(make_record("a","astar","navigation pathfinding","Windows AMD",
        Outcome::Success,EvidenceKind::Verified,IdentityState::VerifiedContentId));
    source.records.push_back(make_record("b","dijkstra","navigation pathfinding","Linux CPU",
        Outcome::Failure,EvidenceKind::Reproduced,IdentityState::VerifiedContentId));
    source.records.push_back(make_record("c","legacy_astar","navigation pathfinding","Windows AMD",
        Outcome::Success,EvidenceKind::Verified,IdentityState::LegacyUnverified));
    Bm25LearningIndex index;
    if(!index.rebuild(source,true).valid) return 1;
    ContextualLearningSearch search(index);
    TaskContext context{"pathfinding","navigation","Windows AMD","MSVC","bounded memory",""};
    ContextSearchOptions opts{};
    opts.required_workload="navigation";
    opts.required_environment="Windows";
    opts.filter_outcome=true;
    opts.outcome=Outcome::Success;
    opts.filter_evidence=true;
    opts.minimum_evidence=EvidenceKind::Reproduced;
    const auto result=search.search(context,opts);
    if(!result.valid||result.hits.size()!=1u||result.filtered_records!=2u) return 2;
    if(result.hits[0].record_index!=0u) return 3;
    opts.require_verified_identity=true;
    const auto verified=search.search(context,opts);
    if(!verified.valid||verified.hits.size()!=1u) return 4;
    TaskContext empty{};
    if(search.search(empty).valid) return 5;
    if(ContextualLearningSearch::compose_query(context,12u).size()>12u) return 6;
    ContextSearchOptions bad{}; bad.workload_boost=-1.0;
    if(search.search(context,bad).valid) return 7;
    opts.max_results=1u;
    if(search.search(context,opts).hits.size()>1u) return 8;
    std::cout<<"contextual_learning_search_tests: 8 checks passed\n";
    return 0;
}
