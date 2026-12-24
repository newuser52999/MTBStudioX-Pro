#include "mtbx/hi/knowledge_intake.hpp"
#include <algorithm>
#include <cctype>
#include <filesystem>
#include <system_error>
#include <utility>
#include <unordered_set>

namespace mtbx::hi::knowledge {
namespace {
bool bounded_text(const std::string& text,std::size_t maximum,bool required) noexcept {
    if((required&&text.empty())||text.size()>maximum) return false;
    for(unsigned char c:text) {
        if(c==0u) return false;
        if(c<0x20u&&c!='\n'&&c!='\r'&&c!='\t') return false;
        if(c==0x7fu) return false;
    }
    return true;
}
bool valid_kind(Kind kind) noexcept {
    return static_cast<unsigned int>(kind)<=static_cast<unsigned int>(Kind::DesignDecision);
}
bool valid_draft(const IntakeDraft& draft,const IntakeLimits& limits) {
    if(!bounded_text(draft.id,256u,true)||!valid_kind(draft.kind)||
       !bounded_text(draft.title,limits.maximum_title_bytes,true)||
       !bounded_text(draft.summary,limits.maximum_summary_bytes,true)||
       !bounded_text(draft.content,limits.maximum_content_bytes,true)||
       !bounded_text(draft.source_ref,limits.maximum_source_ref_bytes,false)||
       !bounded_text(draft.evidence_ref,limits.maximum_source_ref_bytes,false)||
       draft.tags.size()>limits.maximum_tags) return false;
    std::unordered_set<std::string> unique;
    for(const auto& tag:draft.tags) {
        if(!bounded_text(tag,limits.maximum_tag_bytes,true)) return false;
        std::string normalized=tag;
        std::transform(normalized.begin(),normalized.end(),normalized.begin(),
            [](unsigned char c){return static_cast<char>(std::tolower(c));});
        if(!unique.insert(std::move(normalized)).second) return false;
    }
    return true;
}
} // namespace

IntakeResult approve_and_store(const std::string& snapshot_path,const IntakeDraft& draft,
                               bool user_approved,SnapshotLimits snapshot_limits,
                               IntakeLimits intake_limits) {
    IntakeResult result{};
    if(!user_approved) {
        result.status=IntakeStatus::ApprovalRequired;
        result.message="explicit user approval is required before this draft is stored";
        return result;
    }
    if(snapshot_path.empty()||!valid_draft(draft,intake_limits)) {
        result.status=IntakeStatus::InvalidDraft;
        result.message="draft or snapshot path failed bounded input validation";
        return result;
    }

    SnapshotResult loaded=load_snapshot(snapshot_path,snapshot_limits);
    std::vector<Entry> entries;
    if(loaded.status==SnapshotStatus::OpenError) {
        std::error_code exists_error;
        const bool already_exists=std::filesystem::exists(
            std::filesystem::u8path(snapshot_path),exists_error);
        if(exists_error||already_exists) {
            result.status=IntakeStatus::SnapshotUnavailable;
            result.message="existing snapshot could not be opened; refusing to treat it as an empty database";
            return result;
        }
        // A confirmed absent path is the only valid first-use empty state.
        entries.clear();
    } else if(loaded.status!=SnapshotStatus::Ok) {
        result.status=IntakeStatus::SnapshotUnavailable;
        result.message="existing knowledge snapshot failed validation: "+
            std::string(snapshot_status_name(loaded.status));
        return result;
    } else {
        entries=std::move(loaded.entries);
    }
    if(entries.size()>=snapshot_limits.maximum_entries) {
        result.status=IntakeStatus::SnapshotLimitExceeded;
        result.message="knowledge snapshot entry capacity reached";
        return result;
    }
    if(std::any_of(entries.begin(),entries.end(),[&](const Entry& e){return e.id==draft.id;})) {
        result.status=IntakeStatus::DuplicateId;
        result.message="knowledge entry ID already exists";
        return result;
    }

    Entry entry{};
    entry.id=draft.id;
    entry.kind=draft.kind;
    entry.trust=Trust::Unverified;
    entry.license=LicenseState::Unknown;
    entry.title=draft.title;
    entry.summary=draft.summary;
    entry.content=draft.content;
    entry.tags=draft.tags;
    entry.source_ref=draft.source_ref;
    entry.evidence_ref=draft.evidence_ref;
    entry.correctness_passed=false;
    entry.retired=false;
    if(!valid(entry)) {
        result.status=IntakeStatus::InvalidDraft;
        result.message="draft could not be represented as a valid knowledge entry";
        return result;
    }
    entries.push_back(std::move(entry));
    const SnapshotStatus saved=save_snapshot(snapshot_path,entries,snapshot_limits);
    if(saved!=SnapshotStatus::Ok) {
        result.status=IntakeStatus::SaveFailed;
        result.message="knowledge snapshot save failed: "+std::string(snapshot_status_name(saved));
        return result;
    }
    result.status=IntakeStatus::Saved;
    result.total_entries=entries.size();
    result.message="stored as unverified knowledge; separate provenance, licence and correctness review remains required";
    return result;
}

const char* intake_status_name(IntakeStatus status) noexcept {
    switch(status) {
        case IntakeStatus::Saved:return "Saved";
        case IntakeStatus::ApprovalRequired:return "ApprovalRequired";
        case IntakeStatus::InvalidDraft:return "InvalidDraft";
        case IntakeStatus::DuplicateId:return "DuplicateId";
        case IntakeStatus::SnapshotUnavailable:return "SnapshotUnavailable";
        case IntakeStatus::SnapshotLimitExceeded:return "SnapshotLimitExceeded";
        case IntakeStatus::SaveFailed:return "SaveFailed";
    }
    return "InvalidDraft";
}
} // namespace mtbx::hi::knowledge
