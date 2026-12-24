#include "mtbx/hi/evidence_retrieval.hpp"
#include <filesystem>
#include <iostream>
using namespace mtbx::hi::patch15;
using mtbx::hi::patch12::ExperimentOutcome;
using mtbx::hi::patch12::KnowledgeRecord;
static KnowledgeRecord make_record(const char* id, const char* algorithm, ExperimentOutcome outcome,
                                   const char* lesson, std::uint64_t time) {
    KnowledgeRecord r{};
    r.event_id=id; r.algorithm_id=algorithm; r.algorithm_version="1";
    r.workload_id="racing-120hz"; r.lesson=lesson; r.failure_reason=(outcome==ExperimentOutcome::Improved)?"":"measured regression";
    r.outcome=outcome; r.baseline_score=0.70; r.candidate_score=(outcome==ExperimentOutcome::Improved)?0.82:0.55;
    r.stability_score=0.98; r.recorded_at_unix_ns=time;
    return r;
}
int main() {
    const auto path=std::filesystem::temp_directory_path()/"mtb_hi_patch15"/"knowledge.log";
    std::error_code ec; std::filesystem::remove_all(path.parent_path(),ec);
    mtbx::hi::patch12::LearningRepository repo(path);
    const auto a=make_record("e1","physics/A",ExperimentOutcome::Improved,"good on this workload",100u);
    const auto b=make_record("e2","physics/B",ExperimentOutcome::Regression,"unstable at high speed",200u);
    const auto c=make_record("e3","render/C",ExperimentOutcome::RejectedLicense,"licence not approved",300u);
    if(repo.append(a)!=mtbx::hi::patch12::RepositoryStatus::Ok)return 1;
    if(repo.append(b)!=mtbx::hi::patch12::RepositoryStatus::Ok)return 2;
    if(repo.append(c)!=mtbx::hi::patch12::RepositoryStatus::Ok)return 3;
    Query q{}; q.workload_id="racing-120hz"; q.max_results=10u;
    auto all=retrieve(repo,q);
    if(all.status!=RetrievalStatus::Ok||all.total_matches!=3u||all.records.size()!=3u)return 4;
    if(all.records[0].event_id!="e3"||all.records[1].event_id!="e2")return 5;
    if(all.outcome_counts[static_cast<std::size_t>(ExperimentOutcome::Improved)]!=1u ||
       all.outcome_counts[static_cast<std::size_t>(ExperimentOutcome::Regression)]!=1u ||
       all.outcome_counts[static_cast<std::size_t>(ExperimentOutcome::RejectedLicense)]!=1u)return 6;
    q.algorithm_id="physics/B"; auto one=retrieve(repo,q);
    if(one.total_matches!=1u||one.records[0].lesson!="unstable at high speed")return 7;
    q.algorithm_id.clear(); q.outcomes={ExperimentOutcome::Regression}; auto failed=retrieve(repo,q);
    if(failed.total_matches!=1u||failed.records[0].outcome!=ExperimentOutcome::Regression)return 8;
    q.outcomes.clear(); q.max_results=2u; auto bounded=retrieve(repo,q);
    if(bounded.records.size()!=2u||!bounded.truncated||bounded.total_matches!=3u)return 9;
    q.workload_id.clear(); if(retrieve(repo,q).status!=RetrievalStatus::InvalidQuery)return 10;
    q.workload_id="racing-120hz"; q.max_results=1001u;
    if(retrieve(repo,q).status!=RetrievalStatus::InvalidQuery)return 11;
    q.max_results=10u; q.outcomes={static_cast<ExperimentOutcome>(255u)};
    if(retrieve(repo,q).status!=RetrievalStatus::InvalidQuery)return 12;
    q.outcomes.clear(); q.workload_id="unrelated-workload";
    if(retrieve(repo,q).total_matches!=0u)return 13;
    std::filesystem::remove_all(path.parent_path(),ec);
    std::cout<<"evidence_retrieval_tests: 13 checks passed\n"; return 0;
}
