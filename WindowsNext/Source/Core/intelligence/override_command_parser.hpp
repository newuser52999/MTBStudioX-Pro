#pragma once

// Strict, non-authorising parser for user override requests supplied by chat or TXT.
// Parsing creates a proposal only. Trusted UI confirmation and policy evaluation
// remain separate mandatory steps.

#include "user_override_policy.hpp"

#include <charconv>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <string>
#include <string_view>
#include <system_error>

namespace mtb::ai::override_v1 {

enum class ParseError : std::uint8_t {
  Ok,
  EmptyInput,
  InputTooLarge,
  TooManyLines,
  MalformedLine,
  DuplicateField,
  UnknownField,
  MissingField,
  InvalidValue,
  InvalidDuration
};

struct ParsedOverrideCommand final {
  ParseError error = ParseError::EmptyInput;
  OverrideRequest request{};
  std::string detail;

  [[nodiscard]] bool ok() const noexcept { return error == ParseError::Ok; }
};

inline constexpr std::size_t kMaxCommandBytes = 4096;
inline constexpr std::size_t kMaxCommandLines = 12;
inline constexpr std::size_t kMaxFieldBytes = 2048;

[[nodiscard]] inline std::string_view trim_ascii(std::string_view v) noexcept {
  while (!v.empty() && (v.front() == ' ' || v.front() == '\t' ||
                        v.front() == '\r' || v.front() == '\n')) v.remove_prefix(1);
  while (!v.empty() && (v.back() == ' ' || v.back() == '\t' ||
                        v.back() == '\r' || v.back() == '\n')) v.remove_suffix(1);
  return v;
}

[[nodiscard]] inline bool parse_mode(std::string_view v, OverrideMode& out) noexcept {
  if (v == "Protected") out = OverrideMode::Protected;
  else if (v == "Unprotect") out = OverrideMode::Unprotect;
  else if (v == "Selective") out = OverrideMode::Selective;
  else if (v == "Temporary") out = OverrideMode::Temporary;
  else if (v == "Advanced") out = OverrideMode::Advanced;
  else return false;
  return true;
}

[[nodiscard]] inline bool parse_scope(std::string_view v, OverrideScope& out) noexcept {
  if (v == "WorkflowApproval") out = OverrideScope::WorkflowApproval;
  else if (v == "LearningApproval") out = OverrideScope::LearningApproval;
  else if (v == "ModelRouting") out = OverrideScope::ModelRouting;
  else if (v == "ResearchScope") out = OverrideScope::ResearchScope;
  else if (v == "ProjectOwnedProtection") out = OverrideScope::ProjectOwnedProtection;
  else if (v == "SandboxedExperimentExecution") out = OverrideScope::SandboxedExperimentExecution;
  else if (v == "InternetAccess") out = OverrideScope::InternetAccess;
  else if (v == "ExternalProviderUse") out = OverrideScope::ExternalProviderUse;
  else if (v == "ExternalDataDisclosure") out = OverrideScope::ExternalDataDisclosure;
  else return false;
  return true;
}

[[nodiscard]] inline BoundaryClass boundary_for_scope(OverrideScope scope) noexcept {
  switch (scope) {
    case OverrideScope::ProjectOwnedProtection:
      return BoundaryClass::UserOwnedProjectProtection;
    case OverrideScope::InternetAccess:
    case OverrideScope::ExternalProviderUse:
    case OverrideScope::ExternalDataDisclosure:
      return BoundaryClass::ExternalConnectivity;
    default:
      return BoundaryClass::MtbOwnedWorkflow;
  }
}

[[nodiscard]] inline ParsedOverrideCommand parse_override_command(
    std::string_view input, RequestSource trusted_source,
    std::uint64_t now_ms) {
  ParsedOverrideCommand result;
  if (input.empty()) {
    result.error = ParseError::EmptyInput;
    result.detail = "Override command is empty.";
    return result;
  }
  if (input.size() > kMaxCommandBytes) {
    result.error = ParseError::InputTooLarge;
    result.detail = "Override command exceeds the 4096-byte limit.";
    return result;
  }
  if (static_cast<std::uint8_t>(trusted_source) >
          static_cast<std::uint8_t>(RequestSource::Settings) || now_ms == 0) {
    result.error = ParseError::InvalidValue;
    result.detail = "Invalid trusted source or monotonic timestamp.";
    return result;
  }

  bool have_mode = false, have_task = false, have_scope = false, have_reason = false;
  bool have_duration = false;
  std::size_t lines = 0;
  std::uint64_t duration = 0;
  OverrideRequest request;
  request.source = trusted_source;
  request.now_ms = now_ms;

  auto fail = [&](ParseError error, const char* detail) {
    result.error = error;
    result.detail = detail;
    return result;
  };

  while (!input.empty()) {
    const auto newline = input.find('\n');
    auto line = trim_ascii(input.substr(0, newline));
    input = newline == std::string_view::npos ? std::string_view{} : input.substr(newline + 1);
    if (line.empty() || line.front() == '#') continue;
    if (++lines > kMaxCommandLines) return fail(ParseError::TooManyLines, "Too many command fields.");
    const auto equals = line.find('=');
    if (equals == std::string_view::npos) return fail(ParseError::MalformedLine, "Each field must use key=value syntax.");
    const auto key = trim_ascii(line.substr(0, equals));
    const auto value = trim_ascii(line.substr(equals + 1));
    if (key.empty() || value.empty() || value.size() > kMaxFieldBytes)
      return fail(ParseError::MalformedLine, "Field names and values must be non-empty and bounded.");

    if (key == "mode") {
      if (have_mode) return fail(ParseError::DuplicateField, "Duplicate mode field.");
      have_mode = true;
      if (!parse_mode(value, request.mode)) return fail(ParseError::InvalidValue, "Unknown override mode.");
    } else if (key == "task") {
      if (have_task) return fail(ParseError::DuplicateField, "Duplicate task field.");
      have_task = true;
      request.task_id.assign(value);
    } else if (key == "scope") {
      if (have_scope) return fail(ParseError::DuplicateField, "Duplicate scope field.");
      have_scope = true;
      if (!parse_scope(value, request.scope)) return fail(ParseError::InvalidValue, "Unknown override scope.");
    } else if (key == "reason") {
      if (have_reason) return fail(ParseError::DuplicateField, "Duplicate reason field.");
      have_reason = true;
      request.reason.assign(value);
    } else if (key == "duration_ms") {
      if (have_duration) return fail(ParseError::DuplicateField, "Duplicate duration field.");
      have_duration = true;
      const auto parsed = std::from_chars(value.data(), value.data() + value.size(), duration);
      if (parsed.ec != std::errc{} || parsed.ptr != value.data() + value.size())
        return fail(ParseError::InvalidDuration, "Duration must be an unsigned integer in milliseconds.");
    } else {
      // In particular, fields such as confirmed=true, owner=true, or bypass=all
      // are rejected. The parser never accepts authorisation assertions.
      return fail(ParseError::UnknownField, "Unknown field; confirmation and authority are never accepted from chat/TXT.");
    }
  }

  if (!have_mode || !have_task || !have_scope || !have_reason)
    return fail(ParseError::MissingField, "Required fields: mode, task, scope and reason.");
  if (request.task_id.size() > kMaxTaskIdBytes || request.reason.size() > kMaxReasonBytes)
    return fail(ParseError::InputTooLarge, "Task or reason exceeds its permitted size.");
  if ((request.mode == OverrideMode::Temporary && (!have_duration || duration == 0)) ||
      duration > kMaxTemporaryOverrideMs ||
      (duration != 0 && now_ms > std::numeric_limits<std::uint64_t>::max() - duration))
    return fail(ParseError::InvalidDuration, "Temporary mode requires a valid duration no greater than 24 hours.");

  request.duration_ms = duration;
  request.boundary = boundary_for_scope(request.scope);
  request.explicit_scope = true;
  result.error = ParseError::Ok;
  result.request = std::move(request);
  result.detail = "Parsed proposal only; trusted UI confirmation and policy evaluation are still required.";
  return result;
}

} // namespace mtb::ai::override_v1
