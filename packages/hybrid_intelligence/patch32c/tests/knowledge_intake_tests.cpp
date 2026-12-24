#include "mtbx/hi/knowledge_intake.hpp"
#include <cstdio>
#include <iostream>
#include <string>
using namespace mtbx::hi::knowledge;

int main() {
    const std::string path="mtb_hi_knowledge_intake_test.db";
    std::remove(path.c_str());
    IntakeDraft draft{};
    draft.id="user-note-001";
    draft.kind=Kind::Formula;
    draft.title="XPBD compliance formula";
    draft.summary="User-supplied reference formula and explanation";
    draft.content="compliance = 1 / (stiffness * dt * dt); supplied as inert reference text";
    draft.tags={"physics","xpbd"};
    draft.source_ref="user-upload://formula.txt";
    draft.evidence_ref="user-approved-input";

    auto r=approve_and_store(path,draft,false);
    if(r.status!=IntakeStatus::ApprovalRequired) return 1;
    if(load_snapshot(path).status!=SnapshotStatus::OpenError) return 2;

    r=approve_and_store(path,draft,true);
    if(r.status!=IntakeStatus::Saved||r.total_entries!=1u) return 3;
    auto loaded=load_snapshot(path);
    if(loaded.status!=SnapshotStatus::Ok||loaded.entries.size()!=1u) return 4;
    const auto& e=loaded.entries.front();
    if(e.id!=draft.id||e.kind!=Kind::Formula||e.trust!=Trust::Unverified||
       e.license!=LicenseState::Unknown||e.correctness_passed||e.retired) return 5;
    if(e.content!=draft.content||e.source_ref!=draft.source_ref||
       e.evidence_ref!=draft.evidence_ref||e.tags!=draft.tags) return 6;

    r=approve_and_store(path,draft,true);
    if(r.status!=IntakeStatus::DuplicateId) return 7;

    IntakeDraft bad=draft; bad.id="bad-control"; bad.content="safe\nunsafe";
    bad.content.push_back('\0');
    if(approve_and_store(path,bad,true).status!=IntakeStatus::InvalidDraft) return 8;
    bad=draft; bad.title.clear();
    if(approve_and_store(path,bad,true).status!=IntakeStatus::InvalidDraft) return 9;
    bad=draft; bad.tags={"Physics","physics"};
    if(approve_and_store(path,bad,true).status!=IntakeStatus::InvalidDraft) return 10;

    SnapshotLimits tight{}; tight.maximum_entries=1u;
    IntakeDraft second=draft; second.id="user-note-002";
    if(approve_and_store(path,second,true,tight).status!=IntakeStatus::SnapshotLimitExceeded) return 11;

    SnapshotLimits invalid{}; invalid.maximum_file_bytes=0u;
    if(approve_and_store(path,second,true,invalid).status!=IntakeStatus::SnapshotUnavailable) return 12;

    Query q{}; q.text="XPBD compliance";
    loaded=load_snapshot(path);
    const auto found=search(loaded.entries,q);
    if(found.hits.size()!=1u||loaded.entries[found.hits[0].entry_index].trust!=Trust::Unverified) return 13;

    std::remove(path.c_str());
    std::cout<<"knowledge_intake_tests: 13 checks passed\n";
    return 0;
}
