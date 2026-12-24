#pragma once

// MTBStudioX Pro — scoped user-authorised override policy.
// C++20, header-only. This controls MTB-owned workflow permissions only.
// It is not a mechanism for bypassing third-party access controls, privacy,
// security boundaries, licensing, or safeguards against serious harm.

#include <algorithm>
#include <cstdint>
#include <limits>
#include <string>
#include <utility>
#include <vector>

namespace mtb::ai::override_v1 {

enum class OverrideMode : std::uint8_t {
  Protected,
  Unprotect,
  Selective,
  Temporary,
  Advanced
};

enum class RequestSource : std::uint8_t { Chat, TextFile, Settings };
enum class OverrideScope : std::uint8_t {
  WorkflowApproval,
  LearningApproval,
  ModelRouting,
  ResearchScope,
  ProjectOwnedProtection,
  SandboxedExperimentExecution,
  InternetAccess,
  ExternalProviderUse,
  ExternalDataDisclosure
};
enum class BoundaryClass : std::uint8_t {
  MtbOwnedWorkflow,
  UserOwnedProjectProtection,
  ExternalConnectivity,
  ThirdPartyAccessControl,
  PrivacyOrSecurity,
  SeriousHarm
};
enum class DecisionCode : std::uint8_t {
  Granted,
  DeniedInvalidRequest,
  DeniedNotConfirmed,
  DeniedOutOfScope,
  DeniedOwnerAuthority,
  DeniedInternetConsent,
  DeniedProviderConsent,
  DeniedDataConsent,
  DeniedNonOverridableBoundary,
  DeniedExpired
};

struct PermissionSnapshot final {
  bool internet_enabled = false;
  bool external_provider_allowed = false;
  bool external_data_consent = false;
  bool private_project_data_consent = false;
};

struct OverrideRequest final {
  OverrideMode mode = OverrideMode::Protected;
  RequestSource source = RequestSource::Chat;
  OverrideScope scope = OverrideScope::WorkflowApproval;
  BoundaryClass boundary = BoundaryClass::MtbOwnedWorkflow;
  std::string task_id;
  std::string reason;
  std::uint64_t now_ms = 0;
  std::uint64_t duration_ms = 0; // zero means one-request scope, never permanent
  bool explicit_scope = false;
};

// These values must come from trusted application UI/identity services, never
// from parsed chat text or imported TXT content.
struct AuthorizationContext final {
  bool user_confirmed_in_trusted_ui = false;
  bool project_owner_authorized = false;
};

struct OverrideDecision final {
  DecisionCode code = DecisionCode::DeniedInvalidRequest;
  bool granted = false;
  bool temporary = true;
  std::uint64_t expires_at_ms = 0;
  std::string explanation;
};

struct OverrideAuditEntry final {
  std::string task_id;
  std::string reason;
  RequestSource source = RequestSource::Chat;
  OverrideScope scope = OverrideScope::WorkflowApproval;
  DecisionCode decision = DecisionCode::DeniedInvalidRequest;
  std::uint64_t created_at_ms = 0;
  std::uint64_t expires_at_ms = 0;
};

inline constexpr std::uint64_t kMaxTemporaryOverrideMs = 24ULL * 60ULL * 60ULL * 1000ULL;
inline constexpr std::size_t kMaxTaskIdBytes = 128;
inline constexpr std::size_t kMaxReasonBytes = 2048;
inline constexpr std::size_t kMaxAuditEntries = 4096;

[[nodiscard]] inline bool valid_enum(const OverrideRequest& r) noexcept {
  return static_cast<std::uint8_t>(r.mode) <= static_cast<std::uint8_t>(OverrideMode::Advanced) &&
         static_cast<std::uint8_t>(r.source) <= static_cast<std::uint8_t>(RequestSource::Settings) &&
         static_cast<std::uint8_t>(r.scope) <= static_cast<std::uint8_t>(OverrideScope::ExternalDataDisclosure) &&
         static_cast<std::uint8_t>(r.boundary) <= static_cast<std::uint8_t>(BoundaryClass::SeriousHarm);
}

[[nodiscard]] inline bool non_overridable(BoundaryClass boundary) noexcept {
  return boundary == BoundaryClass::ThirdPartyAccessControl ||
         boundary == BoundaryClass::PrivacyOrSecurity ||
         boundary == BoundaryClass::SeriousHarm;
}

class UserOverridePolicy final {
  OverrideMode mode_ = OverrideMode::Protected;
  std::vector<OverrideAuditEntry> audit_;

  [[nodiscard]] static OverrideDecision deny(DecisionCode code, const char* explanation) {
    return {code, false, true, 0, explanation};
  }

public:
  void set_mode(OverrideMode mode) noexcept {
    if (static_cast<std::uint8_t>(mode) <= static_cast<std::uint8_t>(OverrideMode::Advanced)) {
      mode_ = mode;
    } else {
      mode_ = OverrideMode::Protected;
    }
  }

  [[nodiscard]] OverrideMode mode() const noexcept { return mode_; }

  [[nodiscard]] OverrideDecision evaluate(
      const OverrideRequest& r, const PermissionSnapshot& permissions,
      const AuthorizationContext& authorization = {}) {
    OverrideDecision result;
    if (!valid_enum(r) || r.task_id.empty() || r.task_id.size() > kMaxTaskIdBytes ||
        r.reason.empty() || r.reason.size() > kMaxReasonBytes || r.now_ms == 0 ||
        !r.explicit_scope || r.mode == OverrideMode::Protected || r.mode != mode_) {
      result = deny(DecisionCode::DeniedInvalidRequest,
                    "A valid, explicitly scoped override request is required.");
    } else if (non_overridable(r.boundary)) {
      result = deny(DecisionCode::DeniedNonOverridableBoundary,
                    "This boundary cannot be disabled by an application override.");
    } else if (!authorization.user_confirmed_in_trusted_ui) {
      result = deny(DecisionCode::DeniedNotConfirmed,
                    "The user must explicitly confirm this task-scoped override.");
    } else if (((r.scope == OverrideScope::ProjectOwnedProtection) !=
                (r.boundary == BoundaryClass::UserOwnedProjectProtection)) ||
               ((r.scope == OverrideScope::InternetAccess ||
                 r.scope == OverrideScope::ExternalProviderUse ||
                 r.scope == OverrideScope::ExternalDataDisclosure) !=
                (r.boundary == BoundaryClass::ExternalConnectivity))) {
      result = deny(DecisionCode::DeniedOutOfScope,
                    "Project-protection overrides must use the user-owned project boundary.");
    } else if (r.boundary == BoundaryClass::UserOwnedProjectProtection &&
               !authorization.project_owner_authorized) {
      result = deny(DecisionCode::DeniedOwnerAuthority,
                    "Authorisation for the user-owned project protection was not established.");
    } else if (r.scope == OverrideScope::InternetAccess && !permissions.internet_enabled) {
      result = deny(DecisionCode::DeniedInternetConsent,
                    "Enable internet access separately in the privacy settings first.");
    } else if (r.scope == OverrideScope::ExternalProviderUse &&
               (!permissions.internet_enabled || !permissions.external_provider_allowed)) {
      result = deny(DecisionCode::DeniedProviderConsent,
                    "Internet and external-provider permissions are both required.");
    } else if (r.scope == OverrideScope::ExternalDataDisclosure &&
               (!permissions.internet_enabled || !permissions.external_provider_allowed ||
                !permissions.external_data_consent ||
                !permissions.private_project_data_consent)) {
      result = deny(DecisionCode::DeniedDataConsent,
                    "Explicit external-data and private-project-data consent are required.");
    } else if ((r.mode == OverrideMode::Temporary && r.duration_ms == 0) ||
               r.duration_ms > kMaxTemporaryOverrideMs ||
               (r.duration_ms != 0 && r.now_ms >
                    std::numeric_limits<std::uint64_t>::max() - r.duration_ms)) {
      result = deny(DecisionCode::DeniedInvalidRequest,
                    "The requested override duration is invalid or exceeds 24 hours.");
    } else {
      const bool one_request = r.duration_ms == 0;
      result = {DecisionCode::Granted, true, true,
                one_request ? r.now_ms : r.now_ms + r.duration_ms,
                one_request ? "Granted for this request only."
                            : "Granted for the stated task and temporary duration."};
    }

    if (audit_.size() == kMaxAuditEntries) audit_.erase(audit_.begin());
    audit_.push_back({r.task_id, r.reason, r.source, r.scope, result.code,
                      r.now_ms, result.expires_at_ms});
    return result;
  }

  [[nodiscard]] bool is_active(const OverrideDecision& d,
                               std::uint64_t now_ms) const noexcept {
    return d.granted && now_ms <= d.expires_at_ms;
  }

  // The audit is exposed read-only. Persistent policy changes require a separate,
  // explicit settings workflow; chat/TXT requests cannot silently make them permanent.
  [[nodiscard]] const std::vector<OverrideAuditEntry>& audit() const noexcept {
    return audit_;
  }
};

} // namespace mtb::ai::override_v1
