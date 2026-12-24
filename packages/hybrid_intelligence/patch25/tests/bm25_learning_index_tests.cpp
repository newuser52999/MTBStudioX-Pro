#include "mtbx/hi/bm25_learning_index.hpp"
#include <cmath>
#include <iostream>
#include <string>
using namespace mtbx::hi::learning;
namespace {
IdentifiedRecord record(std::string id,std::string lesson,IdentityState state) {
    LearningRecord r{};
    r.record_id=std::move(id); r.algorithm_name=r.record_id; r.algorithm_version="1";
    r.source_commit_or_hash="test"; r.workload="pathfinding";
    r.environment="CPU"; r.expected_result="valid route"; r.observed_result="valid route";
    r.useful_lesson=std::move(lesson); r.licence="MIT"; r.author_or_source="test";
    r.outcome=Outcome::Success; r.evidence=EvidenceKind::Reproduced;
    return {r,state};
}
}
int main() {
    IdentifiedJournalReadResult source{};
    source.records.push_back(record("astar","bounded dijkstra fallback search",IdentityState::VerifiedContentId));
    source.records.push_back(record("bfs","breadth first search for unweighted grid",IdentityState::VerifiedContentId));
    source.records.push_back(record("legacy","bounded dijkstra fallback search",IdentityState::LegacyUnverified));
    Bm25LearningIndex index;
    const auto built=index.rebuild(source);
    if(!built.valid||built.indexed_records!=2u||built.skipped_legacy!=1u) return 1;
    const auto hits=index.search("bounded dijkstra");
    if(hits.size()!=1u||hits[0].matched_terms!=2u||!(hits[0].score>0.0)) return 2;
    Bm25Options phrase{}; phrase.exact_phrase_boost=3.0;
    const auto exact=index.search("bounded dijkstra",phrase);
    if(exact.empty()||!exact[0].exact_phrase_match) return 3;
    Bm25Options invalid{}; invalid.b=1.5;
    if(!index.search("dijkstra",invalid).empty()) return 4;
    Bm25Options capped{}; capped.max_results=1u;
    if(index.search("search",capped).size()>1u) return 5;
    const auto with_legacy=index.rebuild(source,true);
    if(!with_legacy.valid||with_legacy.indexed_records!=3u) return 6;
    Bm25Limits tiny{}; tiny.max_records=1u;
    Bm25LearningIndex bounded(tiny);
    if(bounded.rebuild(source).valid) return 7;
    std::cout<<"bm25_learning_index_tests: 7 checks passed\n";
    return 0;
}
