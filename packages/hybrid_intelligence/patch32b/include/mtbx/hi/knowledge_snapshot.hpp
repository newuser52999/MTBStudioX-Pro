#pragma once
#include "mtbx/hi/knowledge_retrieval.hpp"
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace mtbx::hi::knowledge {

struct SnapshotLimits {
    std::size_t maximum_file_bytes{128u*1024u*1024u};
    std::size_t maximum_record_bytes{1024u*1024u};
    std::size_t maximum_entries{250000u};
    std::size_t maximum_tags_per_entry{256u};
};

enum class SnapshotStatus : std::uint8_t {
    Ok, InvalidInput, OpenError, FileLimitExceeded, RecordLimitExceeded,
    RecordTooLarge, InvalidRecord, ChecksumMismatch, UnsupportedVersion,
    DuplicateId, WriteError, ReplaceError
};

struct SnapshotResult {
    SnapshotStatus status{SnapshotStatus::Ok};
    std::size_t entries_processed{0};
    std::size_t line_number{0};
    std::string message;
    std::vector<Entry> entries;
};

// Stores knowledge metadata only; it never serializes or executes implementation code.
// FNV-1a detects accidental corruption, not malicious tampering.
// The caller must serialize concurrent writers targeting the same path.
[[nodiscard]] SnapshotResult load_snapshot(
    const std::string& path, SnapshotLimits limits = {});
[[nodiscard]] SnapshotStatus save_snapshot(
    const std::string& path, const std::vector<Entry>& entries,
    SnapshotLimits limits = {}) noexcept;
[[nodiscard]] const char* snapshot_status_name(SnapshotStatus) noexcept;

} // namespace mtbx::hi::knowledge
