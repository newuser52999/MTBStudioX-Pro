#pragma once
#include "mtbx/hi/development_coordinator.hpp"
#include <string>
namespace mtbx::hi::coordinator {
enum class StoreStatus : unsigned char { Ok, IoError, Corrupt, UnsupportedVersion, LimitExceeded, InvalidRun };
struct StoreResult { StoreStatus status{StoreStatus::InvalidRun}; std::string message; };
[[nodiscard]] StoreResult save_run_atomic(const std::string& path,const Run& run);
[[nodiscard]] StoreResult load_run(const std::string& path,Run& run);
[[nodiscard]] const char* store_status_name(StoreStatus) noexcept;
}
