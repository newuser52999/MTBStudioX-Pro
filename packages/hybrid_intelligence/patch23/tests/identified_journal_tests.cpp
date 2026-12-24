#include "mtbx/hi/identified_journal.hpp"
#include <filesystem>
#include <iostream>
#include <string>

using namespace mtbx::hi::learning;
namespace {
LearningRecord sample(){
    LearningRecord r{};
    r.algorithm_name="D* Lite";
    r.algorithm_version="1";
    r.source_commit_or_hash="test-source";
    r.workload="32x32 grid";
    r.environment="CPU";
    r.expected_result="bounded path";
    r.observed_result="bounded path";
    r.useful_lesson="Bound expansions and retain a deterministic fallback.";
    r.licence="MIT";
    r.author_or_source="unit test";
    r.outcome=Outcome::Success;
    r.evidence=EvidenceKind::Reproduced;
    r.root_cause_confidence=1.0;
    return r;
}
}
int main(){
    const auto path=std::filesystem::temp_directory_path()/"mtb_hi_identified_journal_test.bin";
    std::error_code ec;
    std::filesystem::remove(path,ec);
    IdentifiedLearningJournal journal(path);
    auto record=sample();
    if(!journal.append(record).valid) return 1;
    const auto first=journal.read_all();
    if(!first.clean_end||first.records.size()!=1u||first.verified_count!=1u) return 2;
    if(journal.append(record).valid) return 3;
    auto changed=sample();
    changed.algorithm_version="2";
    if(!journal.append(changed).valid) return 4;
    const auto second=journal.read_all();
    if(!second.clean_end||second.records.size()!=2u||second.verified_count!=2u) return 5;
    if(!verify_content_id(second.records[0].record).valid) return 6;
    std::filesystem::remove(path,ec);
    std::cout<<"identified_journal_tests: 6 checks passed\n";
    return 0;
}
