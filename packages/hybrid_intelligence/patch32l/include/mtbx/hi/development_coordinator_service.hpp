#pragma once
#include "mtbx/hi/experiment_coordinator_bridge.hpp"
#include "mtbx/hi/development_coordinator_store.hpp"
#include <string>
namespace mtbx::hi::service {
enum class ServiceStatus : unsigned char {
 Ok, DestinationExists, InvalidPath, BridgeRejected, ApprovalTransitionRejected, PersistenceFailed
};
struct ServiceResult { ServiceStatus status{ServiceStatus::InvalidPath}; std::string message; };
[[nodiscard]] ServiceResult import_review_and_persist(
 const experiment::Record& experiment_record,
 const bridge::Metadata& metadata,
 const std::string& destination_path,
 coordinator::Run& persisted_run);
[[nodiscard]] const char* service_status_name(ServiceStatus) noexcept;
}
