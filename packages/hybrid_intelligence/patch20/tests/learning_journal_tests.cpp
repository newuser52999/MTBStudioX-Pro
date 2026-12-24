#include "mtbx/hi/learning_journal.hpp"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>

using namespace mtbx::hi::learning;
static LearningRecord sample() {
    LearningRecord r{}; r.record_id="failure-0001"; r.algorithm_name="astar";
    r.algorithm_version="2.1"; r.source_commit_or_hash="sha256:fixture";
    r.workload="grid-64x64"; r.environment="C++20 CPU";
    r.expected_result="optimal path"; r.observed_result="expanded excessive nodes";
    r.reproduction_reference="test://astar-case-7"; r.root_cause="heuristic scaled incorrectly";
    r.useful_lesson="keep heuristic units consistent with edge costs";
    r.limitations="fixture only"; r.licence="MIT"; r.author_or_source="unit test";
    r.outcome=Outcome::Failure; r.failure_class=FailureClass::Performance;
    r.evidence=EvidenceKind::Reproduced; r.root_cause_confidence=0.75;
    r.measurement={"expanded_nodes",4096.0,"nodes",3}; return r;
}
int main() {
    const auto path=std::filesystem::temp_directory_path()/"mtb_hi_learning_journal_test.bin";
    std::error_code ec; std::filesystem::remove(path,ec);
    LearningJournal journal(path); const auto r=sample();
    if(!journal.append(r).valid) return 1;
    if(!journal.append(r).valid) return 2;
    auto read=journal.read_all();
    if(!read.clean_end || read.records.size()!=2u) return 3;
    if(read.records[0].algorithm_name!="astar" || read.records[0].measurement.sample_count!=3u) return 4;
    { std::ofstream tail(path,std::ios::binary|std::ios::app); tail.write("MT",2); }
    read=journal.read_all();
    if(read.clean_end || read.records.size()!=2u) return 5;
    if(read.valid_bytes==0u) return 6;
    auto bad=r; bad.useful_lesson.clear();
    if(journal.append(bad).valid) return 7;
    std::filesystem::remove(path,ec);
    std::cout<<"learning_journal_tests: 7 checks passed\n";
    return 0;
}
