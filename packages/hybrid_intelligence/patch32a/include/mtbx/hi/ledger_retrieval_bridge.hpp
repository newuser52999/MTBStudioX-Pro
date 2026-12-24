#pragma once
#include "mtbx/hi/knowledge_retrieval.hpp"
#include "mtbx/hi/learning_ledger.hpp"
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace mtbx::hi::knowledge {

struct LedgerReadLimits {
    std::size_t maximum_file_bytes{64u*1024u*1024u};
    std::size_t maximum_record_bytes{64u*1024u};
    std::size_t maximum_records{100000u};
};

enum class LedgerReadStatus : std::uint8_t {
    Ok, OpenError, FileLimitExceeded, RecordLimitExceeded,
    RecordTooLarge, InvalidRecord, ChecksumMismatch, UnsupportedVersion, IoError
};

struct LedgerReadResult {
    LedgerReadStatus status{LedgerReadStatus::Ok};
    std::size_t records_loaded{0};
    std::size_t line_number{0};
    std::string message;
    std::vector<Entry> entries;
};

// Reads the append-only Patch 31 ledger. Never repairs, truncates or modifies it.
// FNV-1a is used only for accidental-corruption detection, not authenticity.
[[nodiscard]] LedgerReadResult load_learning_ledger(
    const std::string& path, LedgerReadLimits limits = {});

[[nodiscard]] const char* ledger_read_status_name(LedgerReadStatus) noexcept;

} // namespace mtbx::hi::knowledge
