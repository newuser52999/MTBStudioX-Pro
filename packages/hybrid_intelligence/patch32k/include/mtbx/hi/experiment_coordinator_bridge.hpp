#pragma once
#include "mtbx/hi/development_coordinator.hpp"
#include "mtbx/hi/experiment_governance.hpp"
#include <string>
namespace mtbx::hi::bridge {
enum class BridgeStatus : unsigned char {
 Ok, InvalidExperiment, MissingMetadata, LicenceNotApproved,
 SandboxNotVerified, EvidenceMismatch, CandidateNotPromising, CoordinatorRejected
};
struct Metadata {
 std::string research_ref;
 std::string licence_review_ref;
 std::string learning_ref;
 std::string failure_lesson_ref;
 bool research_used_network{false};
 bool licence_review_approved{false};
};
struct BridgeResult { BridgeStatus status{BridgeStatus::InvalidExperiment}; std::string message; };
[[nodiscard]] BridgeResult import_completed_experiment(
 const experiment::Record& record,const Metadata& metadata,coordinator::Run& destination);
[[nodiscard]] const char* bridge_status_name(BridgeStatus) noexcept;
}
