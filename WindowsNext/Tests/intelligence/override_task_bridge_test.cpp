#include "../../Source/Core/intelligence/override_task_bridge.hpp"

#include <cstdint>
#include <iostream>
#include <string>
#include <type_traits>

namespace {
int failures = 0;
void check(bool ok, const char* label) {
  if (!ok) { ++failures; std::cerr << "FAIL: " << label << '\n'; }
}
}

int main() {
  using namespace mtb::ai::override_v1;
  static_assert(std::is_default_constructible_v<TaskAuthorization>);
  static_assert(std::is_copy_constructible_v<TaskAuthorization>);
  static_assert(!std::is_aggregate_v<TaskAuthorization>);
  UserOverridePolicy policy;
  policy.set_mode(OverrideMode::Temporary);
  OverrideTaskBridge bridge(policy, 4);
  const AuthorizationContext confirmed{true, false};
  const PermissionSnapshot no_network{};
  const std::string command =
      "mode=Temporary\n"
      "task=learn-restir\n"
      "scope=LearningApproval\n"
      "reason=Research and retain algorithm knowledge\n"
      "duration_ms=60000\n";

  auto submitted = bridge.submit(command, RequestSource::Chat, 1000,
                                 no_network, confirmed);
  check(submitted.ok() && submitted.grant.grant_id != 0,
        "Chat command becomes a bounded task grant after trusted confirmation");
  check(submitted.grant.task_id == "learn-restir" &&
        submitted.grant.scope == OverrideScope::LearningApproval,
        "Grant carries exact task and permission scope");

  TaskAuthorization auth;
  check(bridge.begin_task(submitted.grant.grant_id, "wrong-task", 1001, auth) ==
            SubmissionCode::WrongTask,
        "Grant cannot be used for another task");
  check(bridge.begin_task(submitted.grant.grant_id, "learn-restir", 1001, auth) ==
            SubmissionCode::Granted && auth.valid(),
        "Correct task consumes grant once and receives task authorization");
  check(auth.task_id() == "learn-restir" &&
        auth.scope() == OverrideScope::LearningApproval &&
        auth.expires_at_ms() == submitted.grant.expires_at_ms,
        "Opaque task token exposes read-only task scope and expiry");
  check(bridge.task_authorized(auth, 2000),
        "Task authorization remains valid before expiry");
  check(bridge.begin_task(submitted.grant.grant_id, "learn-restir", 2000, auth) ==
            SubmissionCode::AlreadyStarted,
        "Grant cannot start a second task");
  check(!bridge.task_authorized(auth, 61001),
        "Task authorization expires at its configured deadline");
  check(bridge.finish_task(submitted.grant.grant_id) == SubmissionCode::Granted,
        "Task can be explicitly finished");
  check(bridge.finish_task(submitted.grant.grant_id) == SubmissionCode::Finished,
        "Finished task cannot be finished or resumed twice");
  check(!bridge.task_authorized(auth, 2000),
        "Finished task authorization is revoked immediately");
  check(bridge.prune(2000) == 1, "Finished grant state can be reclaimed");

  const std::string one_shot =
      "mode=Selective\n"
      "task=learn-one-topic\n"
      "scope=LearningApproval\n"
      "reason=One request learning approval\n";
  policy.set_mode(OverrideMode::Selective);
  auto single = bridge.submit(one_shot, RequestSource::TextFile, 7000,
                              no_network, confirmed);
  check(single.ok() && single.grant.one_request,
        "TXT command produces one-request grant when no duration is specified");
  TaskAuthorization single_auth;
  check(bridge.begin_task(single.grant.grant_id, "learn-one-topic", 7000, single_auth) ==
            SubmissionCode::Granted,
        "One-request grant can be consumed at issuance tick");
  check(!bridge.task_authorized(single_auth, 7001),
        "One-request task grant expires immediately after issuance tick");
  check(bridge.finish_task(single.grant.grant_id) == SubmissionCode::Granted,
        "One-request task can be closed after completion");
  check(bridge.prune(7001) == 1, "Completed one-request grant state can be reclaimed");

  auto no_consent = bridge.submit(command, RequestSource::TextFile, 8000,
                                  no_network, AuthorizationContext{});
  check(no_consent.code == SubmissionCode::PolicyRejected &&
        no_consent.policy_error == DecisionCode::DeniedNotConfirmed,
        "Chat/TXT task cannot self-authorise without trusted UI confirmation");

  policy.set_mode(OverrideMode::Temporary);
  const auto full1 = bridge.submit(command, RequestSource::Chat, 9000, no_network, confirmed);
  const auto full2 = bridge.submit(command, RequestSource::Chat, 9001, no_network, confirmed);
  const auto full3 = bridge.submit(command, RequestSource::Chat, 9002, no_network, confirmed);
  check(full1.ok() && full2.ok() && full3.ok(), "Grant table accepts entries up to configured cap");
  const auto full4 = bridge.submit(command, RequestSource::Chat, 9003, no_network, confirmed);
  check(full4.ok(), "Grant table accepts its final available slot");
  const auto full5 = bridge.submit(command, RequestSource::Chat, 9004, no_network, confirmed);
  check(full5.code == SubmissionCode::GrantCapacityReached,
        "Grant table rejects overflow instead of growing without bound");
  check(bridge.prune(70000) >= 4, "Expired grants can be pruned");
  check(bridge.pending_count() == 0, "Pruning bounds retained grant state");

  std::cout << "override_task_bridge_test: " << (failures == 0 ? "PASS" : "FAIL")
            << " (" << failures << " failures)\n";
  return failures == 0 ? 0 : 1;
}
