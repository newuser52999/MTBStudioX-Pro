#include "mtbx/hi/ledger_retrieval_bridge.hpp"
#include <cstdio>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>

using namespace mtbx::hi::knowledge;

int main() {
    const std::string path="mtb_hi_ledger_bridge_test.log";
    const std::string corrupt_path="mtb_hi_ledger_bridge_corrupt_test.log";
    std::remove(path.c_str());
    std::remove(corrupt_path.c_str());

    learning::Record rejected{};
    rejected.record_id="lesson-001";
    rejected.algorithm_id="solver-old";
    rejected.algorithm_version="1.2";
    rejected.workload_id="cloth-10k";
    rejected.platform_id="amd-uma-cpu";
    rejected.evidence_ref="bench://run/42";
    rejected.outcome=learning::Outcome::Rejected;
    rejected.artifact_state=learning::ArtifactState::ReferenceOnly;
    rejected.reason="p95 latency regressed";
    rejected.lesson="retain old solver for small meshes";
    rejected.limitations="tested only on 10k cloth";
    rejected.restoration_condition="restore if new solver fails small-mesh workloads";
    rejected.created_at_ns=123456u;
    rejected.correctness_verified=true;
    if(learning::append_record(path,rejected)!=learning::AppendStatus::Appended) return 1;

    auto loaded=load_learning_ledger(path);
    if(loaded.status!=LedgerReadStatus::Ok||loaded.records_loaded!=1u||loaded.entries.size()!=1u) return 2;
    const Entry& e=loaded.entries[0];
    if(e.id!="lesson-001"||e.kind!=Kind::FailureLesson||e.trust!=Trust::Unverified||
       e.license!=LicenseState::Unknown||!e.correctness_passed||e.retired) return 3;
    if(e.summary.find("retain old solver")==std::string::npos||
       e.content.find("p95 latency regressed")==std::string::npos||
       e.evidence_ref!="bench://run/42") return 4;

    Query q{}; q.text="small meshes"; q.include_retired=true;
    const auto found=search(loaded.entries,q);
    if(found.hits.size()!=1u||found.hits[0].entry_index!=0u) return 5;

    learning::Record sparse=rejected;
    sparse.record_id="lesson-optional-empty";
    sparse.replacement_id.clear();
    sparse.limitations.clear();
    sparse.restoration_condition.clear();
    if(learning::append_record(path,sparse)!=learning::AppendStatus::Appended) return 6;
    loaded=load_learning_ledger(path);
    if(loaded.status!=LedgerReadStatus::Ok||loaded.records_loaded!=2u||
       !loaded.entries[1].replacement_id.empty()) return 7;

    learning::Record active=rejected;
    active.record_id="lesson-002";
    active.outcome=learning::Outcome::Accepted;
    active.artifact_state=learning::ArtifactState::Active;
    active.lesson="new solver is faster on large meshes";
    active.created_at_ns=123457u;
    if(learning::append_record(path,active)!=learning::AppendStatus::Appended) return 8;
    loaded=load_learning_ledger(path);
    if(loaded.status!=LedgerReadStatus::Ok||loaded.records_loaded!=3u||loaded.entries.size()!=3u) return 9;
    if(loaded.entries[2].kind!=Kind::Algorithm||loaded.entries[2].retired) return 10;

    LedgerReadLimits tiny{};
    tiny.maximum_file_bytes=16u;
    if(load_learning_ledger(path,tiny).status!=LedgerReadStatus::FileLimitExceeded) return 11;
    LedgerReadLimits short_record{};
    short_record.maximum_record_bytes=32u;
    if(load_learning_ledger(path,short_record).status!=LedgerReadStatus::RecordTooLarge) return 12;
    LedgerReadLimits one_record{};
    one_record.maximum_records=1u;
    if(load_learning_ledger(path,one_record).status!=LedgerReadStatus::RecordLimitExceeded) return 13;
    LedgerReadLimits invalid_limits{};
    invalid_limits.maximum_records=0u;
    if(load_learning_ledger(path,invalid_limits).status!=LedgerReadStatus::InvalidRecord) return 14;

    std::ifstream input(path,std::ios::binary);
    std::string bytes((std::istreambuf_iterator<char>(input)),{});
    const auto marker=bytes.rfind('#');
    if(marker==std::string::npos||marker+1u>=bytes.size()) return 15;
    bytes[marker+1u]=(bytes[marker+1u]=='0')?'1':'0';
    {
        std::ofstream output(corrupt_path,std::ios::binary|std::ios::trunc);
        output.write(bytes.data(),static_cast<std::streamsize>(bytes.size()));
        if(!output.good()) return 16;
    }
    const auto corrupt_result=load_learning_ledger(corrupt_path);\n    if(corrupt_result.status!=LedgerReadStatus::ChecksumMismatch||\n       !corrupt_result.entries.empty()||corrupt_result.records_loaded!=0u) return 17;

    const std::string missing="mtb_hi_missing_ledger_dir/file.log";
    if(load_learning_ledger(missing).status!=LedgerReadStatus::OpenError) return 18;
    std::remove(path.c_str());
    std::remove(corrupt_path.c_str());
    std::cout<<"ledger_retrieval_bridge_tests: 18 checks passed\n";
    return 0;
}
