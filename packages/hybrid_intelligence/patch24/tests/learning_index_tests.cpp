#include "mtbx/hi/learning_index.hpp"
#include <iostream>
#include <string>

using namespace mtbx::hi::learning;
namespace {
IdentifiedRecord make_record(std::string name,std::string lesson,IdentityState state) {
    LearningRecord r{};
    r.record_id=std::move(name);
    r.algorithm_name=r.record_id;
    r.algorithm_version="1";
    r.source_commit_or_hash="test";
    r.workload="navigation grid";
    r.environment="CPU";
    r.expected_result="valid path";
    r.observed_result="valid path";
    r.useful_lesson=std::move(lesson);
    r.licence="MIT";
    r.author_or_source="test";
    r.outcome=Outcome::Success;
    r.evidence=EvidenceKind::Reproduced;
    return {r,state};
}
}
int main() {
    IdentifiedJournalReadResult source{};
    source.records.push_back(make_record("astar","bounded search fallback",IdentityState::VerifiedContentId));
    source.records.push_back(make_record("dijkstra","nonnegative edge weights",IdentityState::VerifiedContentId));
    source.records.push_back(make_record("legacy","bounded search old note",IdentityState::LegacyUnverified));
    LearningIndex index;
    const auto built=index.rebuild(source);
    if(!built.valid||built.indexed_records!=2u||built.skipped_legacy!=1u) return 1;
    const auto hits=index.search("BOUNDED search");
    if(hits.size()!=1u||hits[0].matched_terms!=2u) return 2;
    if(index.search("unknown").size()!=0u) return 3;
    const auto legacy=index.rebuild(source,true);
    if(!legacy.valid||legacy.indexed_records!=3u) return 4;
    if(index.search("old note").size()!=1u) return 5;
    IndexLimits tiny{}; tiny.max_records=1u;
    LearningIndex bounded(tiny);
    if(bounded.rebuild(source).valid) return 6;
    std::cout<<"learning_index_tests: 6 checks passed\n";
    return 0;
}
