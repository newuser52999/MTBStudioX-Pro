#include "mtbx/hi/knowledge_snapshot.hpp"
#include <cstdio>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
#include <vector>
using namespace mtbx::hi::knowledge;

static Entry make_entry(std::string id,std::string title) {
    Entry e{};
    e.id=std::move(id); e.title=std::move(title);
    e.summary="durable formula and failure lesson";
    e.content="fixed timestep deterministic AMD CPU benchmark";
    e.tags={"physics","amd-uma","formula:xpbd"};
    e.evidence_ref="bench://evidence/1";
    e.source_ref="https://example.invalid/source";
    e.replacement_id="solver-next";
    e.kind=Kind::FailureLesson; e.trust=Trust::Reviewed;
    e.license=LicenseState::Approved; e.correctness_passed=true;
    return e;
}
int main() {
    const std::string path="mtb_hi_knowledge_snapshot_test.db";
    const std::string bad="mtb_hi_knowledge_snapshot_corrupt.db";
    std::remove(path.c_str()); std::remove(bad.c_str());
    std::vector<Entry> entries{make_entry("formula-1","XPBD constraints"),make_entry("lesson-2","Old solver lesson")};
    if(save_snapshot(path,entries)!=SnapshotStatus::Ok) return 1;
    auto loaded=load_snapshot(path);
    if(loaded.status!=SnapshotStatus::Ok||loaded.entries_processed!=2u||loaded.entries.size()!=2u) return 2;
    const auto& e=loaded.entries[0];
    if(e.id!=entries[0].id||e.tags!=entries[0].tags||e.evidence_ref!=entries[0].evidence_ref||
       e.source_ref!=entries[0].source_ref||e.replacement_id!=entries[0].replacement_id||
       e.trust!=Trust::Reviewed||e.license!=LicenseState::Approved||!e.correctness_passed) return 3;
    Query q{}; q.text="XPBD constraints"; q.require_reviewed=true;
    const auto hits=search(loaded.entries,q);
    if(hits.hits.size()!=1u||loaded.entries[hits.hits[0].entry_index].id!="formula-1") return 4;

    auto replacement=entries; replacement[0].summary="updated durable learning record";
    if(save_snapshot(path,replacement)!=SnapshotStatus::Ok) return 5;
    loaded=load_snapshot(path);
    if(loaded.status!=SnapshotStatus::Ok||loaded.entries[0].summary!="updated durable learning record") return 6;

    auto duplicate=entries; duplicate[1].id=duplicate[0].id;
    if(save_snapshot(path,duplicate)!=SnapshotStatus::DuplicateId) return 7;
    if(save_snapshot(path,std::vector<Entry>{Entry{}})!=SnapshotStatus::InvalidRecord) return 8;

    SnapshotLimits file_limit{}; file_limit.maximum_file_bytes=8u;
    if(load_snapshot(path,file_limit).status!=SnapshotStatus::FileLimitExceeded) return 9;
    SnapshotLimits record_limit{}; record_limit.maximum_record_bytes=32u;
    if(load_snapshot(path,record_limit).status!=SnapshotStatus::RecordTooLarge) return 10;
    SnapshotLimits count_limit{}; count_limit.maximum_entries=1u;
    if(load_snapshot(path,count_limit).status!=SnapshotStatus::RecordLimitExceeded) return 11;

    std::ifstream in(path,std::ios::binary);
    std::string bytes((std::istreambuf_iterator<char>(in)),{});
    const auto marker=bytes.rfind('#');
    if(marker==std::string::npos||marker+1u>=bytes.size()) return 12;
    bytes[marker+1u]=(bytes[marker+1u]=='0')?'1':'0';
    { std::ofstream out(bad,std::ios::binary|std::ios::trunc); out.write(bytes.data(),static_cast<std::streamsize>(bytes.size())); }
    loaded=load_snapshot(bad);
    if(loaded.status!=SnapshotStatus::ChecksumMismatch||!loaded.entries.empty()||loaded.entries_processed!=0u) return 13;

    if(load_snapshot("mtb_hi_no_such_folder/file.db").status!=SnapshotStatus::OpenError) return 14;
    if(save_snapshot("",entries)!=SnapshotStatus::InvalidInput) return 15;
    if(save_snapshot(path,entries,SnapshotLimits{0u,1024u,10u,10u})!=SnapshotStatus::InvalidInput) return 16;
    std::remove(path.c_str()); std::remove(bad.c_str());
    std::cout<<"knowledge_snapshot_tests: 16 checks passed\n";
    return 0;
}
