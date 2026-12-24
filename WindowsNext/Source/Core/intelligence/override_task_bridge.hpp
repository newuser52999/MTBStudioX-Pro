#pragma once

// Converts parsed chat/TXT override proposals into single-use task authorisations.
// This bridge does not execute arbitrary code or tasks. The application executor
// must separately enforce the returned scope and call finish_task on completion.

#include "override_command_parser.hpp"

#include <algorithm>
#include <cstdint>
#include <limits>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

namespace mtb::ai::override_v1 {

enum class SubmissionCode : std::uint8_t {
  Granted,
  ParseRejected,
  PolicyRejected,
  GrantCapacityReached,
  UnknownGrant,
  WrongTask,
  AlreadyStarted,
  Expired,
  NotStarted,
  Finished
};

struct TaskGrant final {
  std::uint64_t grant_id = 0;
  std::string task_id;
  OverrideScope scope = OverrideScope::WorkflowApproval;
  std::uint64_t expires_at_ms = 0;
  bool one_request = true;
};

struct SubmissionResult final {
  SubmissionCode code = SubmissionCode::ParseRejected;
  ParseError parse_error = ParseError::Ok;
  DecisionCode policy_error = DecisionCode::DeniedInvalidRequest;
  TaskGrant grant{};
  std::string explanation;
  [[nodiscard]] bool ok() const noexcept { return code == SubmissionCode::Granted; }
};

class TaskAuthorization final {
  friend class OverrideTaskBridge;

  std::uint64_t grant_id_ = 0;
  std::string task_id_;
  OverrideScope scope_ = OverrideScope::WorkflowApproval;
  std::uint64_t expires_at_ms_ = 0;

  TaskAuthorization() = default;

public:
  TaskAuthorization(const TaskAuthorization&) = default;
  TaskAuthorization& operator=(const TaskAuthorization&) = default;

  [[nodiscard]] bool valid() const noexcept { return grant_id_ != 0; }
  [[nodiscard]] std::string_view task_id() const noexcept { return task_id_; }
  [[nodiscard]] OverrideScope scope() const noexcept { return scope_; }
  [[nodiscard]] std::uint64_t expires_at_ms() const noexcept { return expires_at_ms_; }
};

class OverrideTaskBridge final {
  struct GrantState final {
    TaskGrant grant;
    bool started = false;
    bool finished = false;
  };

  UserOverridePolicy& policy_;
  mutable std::mutex mutex_;
  std::vector<GrantState> grants_;
  std::uint64_t next_grant_id_ = 1;
  std::size_t max_grants_;

  [[nodiscard]] GrantState* find(std::uint64_t id) noexcept {
    for (auto& state : grants_) if (state.grant.grant_id == id) return &state;
    return nullptr;
  }

public:
  explicit OverrideTaskBridge(UserOverridePolicy& policy, std::size_t max_grants = 256)
      : policy_(policy), max_grants_(max_grants) {}

  [[nodiscard]] SubmissionResult submit(
      std::string_view command, RequestSource source, std::uint64_t now_ms,
      const PermissionSnapshot& permissions,
      const AuthorizationContext& authorization) {
    const auto parsed = parse_override_command(command, source, now_ms);
    if (!parsed.ok()) {
      return {SubmissionCode::ParseRejected, parsed.error,
              DecisionCode::DeniedInvalidRequest, {}, parsed.detail};
    }

    std::lock_guard<std::mutex> lock(mutex_);
    if (max_grants_ == 0 || grants_.size() >= max_grants_ ||
        next_grant_id_ == std::numeric_limits<std::uint64_t>::max()) {
      return {SubmissionCode::GrantCapacityReached, ParseError::Ok,
              DecisionCode::DeniedInvalidRequest, {},
              "Grant capacity reached; expire or clear old task grants."};
    }

    const auto decision = policy_.evaluate(parsed.request, permissions, authorization);
    if (!decision.granted) {
      return {SubmissionCode::PolicyRejected, ParseError::Ok, decision.code, {},
              decision.explanation};
    }

    TaskGrant grant;
    grant.grant_id = next_grant_id_++;
    grant.task_id = parsed.request.task_id;
    grant.scope = parsed.request.scope;
    grant.expires_at_ms = decision.expires_at_ms;
    grant.one_request = parsed.request.duration_ms == 0;
    grants_.push_back({grant, false, false});
    return {SubmissionCode::Granted, ParseError::Ok, DecisionCode::Granted,
            std::move(grant), decision.explanation};
  }

  // Starting a task consumes its grant exactly once. A zero-duration grant
  // must be started at the same monotonic tick at which it was issued.
  [[nodiscard]] SubmissionCode begin_task(
      std::uint64_t grant_id, std::string_view task_id, std::uint64_t now_ms,
      TaskAuthorization& out) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto* state = find(grant_id);
    if (!state) return SubmissionCode::UnknownGrant;
    if (state->finished) return SubmissionCode::Finished;
    if (state->started) return SubmissionCode::AlreadyStarted;
    if (state->grant.task_id != task_id) return SubmissionCode::WrongTask;
    if (now_ms > state->grant.expires_at_ms) return SubmissionCode::Expired;

    state->started = true;
    out.grant_id_ = state->grant.grant_id;
    out.task_id_ = state->grant.task_id;
    out.scope_ = state->grant.scope;
    out.expires_at_ms_ = state->grant.expires_at_ms;
    return SubmissionCode::Granted;
  }

  [[nodiscard]] bool task_authorized(
      const TaskAuthorization& auth, std::uint64_t now_ms) const {
    if (!auth.valid()) return false;
    std::lock_guard<std::mutex> lock(mutex_);
    for (const auto& state : grants_) {
      if (state.grant.grant_id != auth.grant_id_) continue;
      return state.started && !state.finished &&
             state.grant.task_id == auth.task_id_ &&
             state.grant.scope == auth.scope_ &&
             now_ms <= state.grant.expires_at_ms &&
             auth.expires_at_ms_ == state.grant.expires_at_ms;
    }
    return false;
  }

  [[nodiscard]] SubmissionCode finish_task(std::uint64_t grant_id) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto* state = find(grant_id);
    if (!state) return SubmissionCode::UnknownGrant;
    if (!state->started) return SubmissionCode::NotStarted;
    if (state->finished) return SubmissionCode::Finished;
    state->finished = true;
    return SubmissionCode::Granted;
  }

  // Remove expired or finished grants; callers should run this periodically
  // from the owning application service, not from a hidden background thread.
  std::size_t prune(std::uint64_t now_ms) {
    std::lock_guard<std::mutex> lock(mutex_);
    const auto before = grants_.size();
    grants_.erase(std::remove_if(grants_.begin(), grants_.end(),
        [now_ms](const GrantState& s) {
          return s.finished || now_ms > s.grant.expires_at_ms;
        }), grants_.end());
    return before - grants_.size();
  }

  [[nodiscard]] std::size_t pending_count() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return grants_.size();
  }
};

} // namespace mtb::ai::override_v1
