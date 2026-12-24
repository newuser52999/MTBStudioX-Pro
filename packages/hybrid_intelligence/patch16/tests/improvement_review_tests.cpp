#include "mtbx/hi/discovery_learning_bridge.hpp"
#include "mtbx/hi/improvement_review.hpp"
#include <filesystem>
#include <iostream>
using namespace mtbx::hi::patch16;
using mtbx::hi::patch11::Candidate;
using mtbx::hi::patch11::Policy;
using mtbx::hi::patch12::ExperimentOutcome;
using mtbx::hi::patch12::KnowledgeRecord;
static KnowledgeRecord record(const char* event, ExperimentOutcome outcome, std::uint64_t time) {
    KnowledgeRecord r{};
    r.event_id=event; r.algorithm_id="physics/contact"; r.algorithm_version="old";
    r.workload_id="fighting-120hz"; r.lesson="retain measured reason";
    r.failure_reason=(outcome==ExperimentOutcome::Improved)?"":"prior measured failure";
    r.outcome=outcome; r.baseline_score=0.70; r.candidate_score=0.60;
    r.stability_score=0.98; r.recorded_at_unix_ns=time; return r;
}
static Candidate candidate() {
    Candidate c{};
    c.algorithm_id="physics/contact"; c.version="new"; c.workload_id="fighting-120hz";
    c.source_uri="https://example.invalid/source"; c.evidence_digest="sha256:example";
    c.license_id="MIT"; c.lesson="Improved contact stability under the declared fighting workload.";
    c.baseline_score=0.70; c.candidate_score=0.82; c.stability=0.99;
    c.estimated_memory_bytes=1024u; c.source_verified=true; c.evidence_verified=true;
    c.license_commercially_approved=true; c.regression_passed=true; c.sandbox_isolated=true;
    return c;
}
int main() {
    const auto root=std::filesystem::temp_directory_path()/"mtb_hi_patch16";
    std::error_code ec; std::filesystem::remove_all(root,ec);
    mtbx::hi::patch12::LearningRepository repo(root/"history.log");
    if(repo.append(record("e1",ExperimentOutcome::Regression,100u))!=mtbx::hi::patch12::RepositoryStatus::Ok)return 1;
    if(repo.append(record("e2",ExperimentOutcome::Improved,200u))!=mtbx::hi::patch12::RepositoryStatus::Ok)return 2;
    Policy p{}; p.workload_id="fighting-120hz"; p.minimum_improvement=0.05;
    p.minimum_stability=0.95; p.memory_budget_bytes=4096u;
    auto c=candidate(); auto r=review_candidate(repo,c,p);
    if(!r.human_review_allowed||!r.historical_regression_warning)return 3;
    if(r.prior_total_matches!=2u||r.prior_records.size()!=2u)return 4;
    if(r.prior_records[0].event_id!="e2")return 5;
    c.regression_passed=false; r=review_candidate(repo,c,p);
    if(r.human_review_allowed||r.evaluation.outcome!=mtbx::hi::patch11::Outcome::RejectRegression)return 6;
    c=candidate(); c.license_commercially_approved=false;
    r=review_candidate(repo,c,p);
    if(r.human_review_allowed||r.evaluation.outcome!=mtbx::hi::patch11::Outcome::RejectLicense)return 7;
    c=candidate(); c.stability=0.50; r=review_candidate(repo,c,p);
    if(r.human_review_allowed||r.evaluation.outcome!=mtbx::hi::patch11::Outcome::RejectStability)return 8;
    c=candidate(); c.estimated_memory_bytes=8192u; r=review_candidate(repo,c,p);
    if(r.human_review_allowed||r.evaluation.outcome!=mtbx::hi::patch11::Outcome::RejectMemory)return 9;
    c=candidate(); c.candidate_score=0.71; r=review_candidate(repo,c,p);
    if(r.human_review_allowed||r.evaluation.outcome!=mtbx::hi::patch11::Outcome::RejectNoImprovement)return 10;
    c=candidate(); c.lesson.clear(); r=review_candidate(repo,c,p);
    if(r.human_review_allowed||r.evaluation.outcome!=mtbx::hi::patch11::Outcome::RejectIncompleteLesson)return 11;
    c=candidate(); c.workload_id="render-120hz"; r=review_candidate(repo,c,p);
    if(r.human_review_allowed||r.evaluation.outcome!=mtbx::hi::patch11::Outcome::RejectWorkload)return 12;
    c=candidate(); r=review_candidate(repo,c,p,0u);
    if(r.human_review_allowed||r.history_status!=mtbx::hi::patch15::RetrievalStatus::InvalidQuery)return 13;
    r=review_candidate(repo,c,p,1001u);
    if(r.human_review_allowed||r.history_status!=mtbx::hi::patch15::RetrievalStatus::InvalidQuery)return 14;
    c=candidate(); c.algorithm_id="physics/unseen"; r=review_candidate(repo,c,p);
    if(!r.human_review_allowed||r.prior_total_matches!=0u||r.historical_regression_warning)return 15;
    if(mtbx::hi::patch12::append_discovery_evaluation(repo,c,r.evaluation,"e3",300u)!=
       mtbx::hi::patch12::RepositoryStatus::Ok)return 16;
    mtbx::hi::patch12::LearningRepository reopened(root/"history.log");
    const auto next=review_candidate(reopened,c,p);
    if(next.prior_records.size()!=1u||next.prior_records.front().event_id!="e3"||
       next.prior_records.front().outcome!=ExperimentOutcome::Improved)return 17;
    std::filesystem::remove_all(root,ec);
    std::cout<<"improvement_review_tests: 17 checks passed\n"; return 0;
}
