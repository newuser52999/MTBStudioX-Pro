#include "../../Source/Core/intelligence/user_override_policy.hpp"

#include <cstdint>
#include <iostream>
#include <limits>

namespace {
int failures = 0;
void check(bool ok, const char* label) {
  if (!ok) { ++failures; std::cerr << "FAIL: " << label << '\n'; }
}
}

int main() {
  using namespace mtb::ai::override_v1;
  UserOverridePolicy policy;
  OverrideRequest req;
  req.mode = OverrideMode::Selective;
  req.source = RequestSource::Chat;
  req.scope = OverrideScope::LearningApproval;
  req.boundary = BoundaryClass::MtbOwnedWorkflow;
  req.task_id = "learn-algorithms-001";
  req.reason = "User explicitly requested learning this algorithm topic";
  req.now_ms = 1000;
  req.explicit_scope = true;
  AuthorizationContext confirmed{true, false};

  check(policy.mode() == OverrideMode::Protected, "Protected is the default mode");
  check(!policy.evaluate(req, {}).granted, "Request fails closed until selected mode matches");
  policy.set_mode(OverrideMode::Selective);
  auto d = policy.evaluate(req, {}, confirmed);
  check(d.granted && d.temporary && d.expires_at_ms == 1000,
        "Chat request grants only one task/request scope");
  check(policy.is_active(d, 1000) && !policy.is_active(d, 1001),
        "One-request grant expires immediately after its request window");
  check(policy.audit().size() == 2, "Granted and denied requests are both audited");

  req.mode = OverrideMode::Temporary;
  req.duration_ms = 60000;
  policy.set_mode(OverrideMode::Temporary);
  d = policy.evaluate(req, {}, confirmed);
  check(d.granted && d.expires_at_ms == 61000 && policy.is_active(d, 60000),
        "Temporary override expires at its requested bounded time");
  req.duration_ms = kMaxTemporaryOverrideMs + 1;
  check(!policy.evaluate(req, {}).granted, "Override duration above 24 hours is rejected");
  req.duration_ms = 0;
  check(!policy.evaluate(req, {}).granted, "Temporary mode requires a non-zero duration");

  req.mode = OverrideMode::Unprotect;
  req.duration_ms = 0;
  req.scope = OverrideScope::ProjectOwnedProtection;
  req.boundary = BoundaryClass::UserOwnedProjectProtection;
  policy.set_mode(OverrideMode::Unprotect);
  check(policy.evaluate(req, {}, confirmed).code == DecisionCode::DeniedOwnerAuthority,
        "User-owned project protection requires owner authorization");
  AuthorizationContext owner_confirmed{true, true};
  check(policy.evaluate(req, {}, owner_confirmed).granted, "Authorized user-owned project protection can be overridden");
  req.boundary = BoundaryClass::MtbOwnedWorkflow;
  check(policy.evaluate(req, {}, confirmed).code == DecisionCode::DeniedOutOfScope,
        "Project protection cannot be disguised as generic workflow override");

  req.scope = OverrideScope::WorkflowApproval;
  req.boundary = BoundaryClass::ThirdPartyAccessControl;
  check(policy.evaluate(req, {}).code == DecisionCode::DeniedNonOverridableBoundary,
        "Third-party access controls are non-overridable");
  req.boundary = BoundaryClass::PrivacyOrSecurity;
  check(policy.evaluate(req, {}).code == DecisionCode::DeniedNonOverridableBoundary,
        "Privacy and security boundaries are non-overridable");
  req.boundary = BoundaryClass::SeriousHarm;
  check(policy.evaluate(req, {}).code == DecisionCode::DeniedNonOverridableBoundary,
        "Serious-harm safeguards are non-overridable");

  req.boundary = BoundaryClass::ExternalConnectivity;
  req.scope = OverrideScope::InternetAccess;
  check(policy.evaluate(req, {}, confirmed).code == DecisionCode::DeniedInternetConsent,
        "Internet override still requires independent internet permission");
  PermissionSnapshot permissions;
  permissions.internet_enabled = true;
  req.scope = OverrideScope::ExternalProviderUse;
  check(policy.evaluate(req, permissions, confirmed).code == DecisionCode::DeniedProviderConsent,
        "External provider requires independent provider consent");
  permissions.external_provider_allowed = true;
  req.scope = OverrideScope::ExternalDataDisclosure;
  check(policy.evaluate(req, permissions, confirmed).code == DecisionCode::DeniedDataConsent,
        "External data disclosure requires separate data consent");
  permissions.external_data_consent = true;
  permissions.private_project_data_consent = true;
  check(policy.evaluate(req, permissions, confirmed).granted,
        "External data disclosure succeeds only after all independent consents");

  req.mode = OverrideMode::Advanced;
  policy.set_mode(OverrideMode::Advanced);
  req.scope = OverrideScope::LearningApproval;
  req.boundary = BoundaryClass::MtbOwnedWorkflow;
  req.duration_ms = 0;
  AuthorizationContext unconfirmed{};
  check(policy.evaluate(req, permissions, unconfirmed).code == DecisionCode::DeniedNotConfirmed,
        "Advanced override still requires explicit user confirmation");

  req.task_id.clear();
  check(policy.evaluate(req, permissions).code == DecisionCode::DeniedInvalidRequest,
        "Empty task identifiers are rejected");
  req.task_id = "valid";
  req.now_ms = std::numeric_limits<std::uint64_t>::max() - 5;
  req.duration_ms = 10;
  req.mode = OverrideMode::Temporary;
  policy.set_mode(OverrideMode::Temporary);
  check(policy.evaluate(req, permissions).code == DecisionCode::DeniedInvalidRequest,
        "Expiry arithmetic overflow is rejected");

  std::cout << "user_override_policy_test: " << (failures == 0 ? "PASS" : "FAIL")
            << " (" << failures << " failures)\n";
  return failures == 0 ? 0 : 1;
}
