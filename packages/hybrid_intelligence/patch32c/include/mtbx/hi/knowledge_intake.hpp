#pragma once
#include "mtbx/hi/knowledge_snapshot.hpp"
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace mtbx::hi::knowledge {

struct IntakeLimits {
    std::size_t maximum_title_bytes{512u};
    std::size_t maximum_summary_bytes{4096u};
    std::size_t maximum_content_bytes{1024u*1024u};
    std::size_t maximum_source_ref_bytes{4096u};
    std::size_t maximum_tags{64u};
    std::size_t maximum_tag_bytes{128u};
};

struct IntakeDraft {
    std::string id; // Caller-supplied stable ID; never silently generated.
    Kind kind{Kind::Algorithm};
    std::string title;
    std::string summary;
    std::string content; // Stored as inert reference text; never compiled or executed.
    std::vector<std::string> tags;
    std::string source_ref;
    std::string evidence_ref;
};

enum class IntakeStatus : std::uint8_t {
    Saved, ApprovalRequired, InvalidDraft, DuplicateId,
    SnapshotUnavailable, SnapshotLimitExceeded, SaveFailed
};

struct IntakeResult {
    IntakeStatus status{IntakeStatus::InvalidDraft};
    std::size_t total_entries{0};
    std::string message;
};

// User approval is an explicit per-draft gate. It does not approve provenance,
// correctness, trust level, licence, or permission to execute supplied code.
[[nodiscard]] IntakeResult approve_and_store(
    const std::string& snapshot_path, const IntakeDraft& draft,
    bool user_approved, SnapshotLimits snapshot_limits = {},
    IntakeLimits intake_limits = {});

[[nodiscard]] const char* intake_status_name(IntakeStatus) noexcept;

} // namespace mtbx::hi::knowledge
