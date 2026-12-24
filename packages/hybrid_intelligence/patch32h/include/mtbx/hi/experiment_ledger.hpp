#pragma once
#include "mtbx/hi/experiment_governance.hpp"
#include <string>
namespace mtbx::hi::experiment {
enum class LedgerStatus : unsigned char { Ok, IoError, Corrupt, UnsupportedVersion, LimitExceeded, InvalidRecord };
struct LedgerResult { LedgerStatus status{LedgerStatus::InvalidRecord}; std::string message; };
[[nodiscard]] LedgerResult save_ledger_atomic(const std::string& path,const Record& record);
[[nodiscard]] LedgerResult load_ledger(const std::string& path,Record& record);
[[nodiscard]] const char* ledger_status_name(LedgerStatus) noexcept;
}
