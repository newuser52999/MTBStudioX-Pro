#include "../../Source/Core/intelligence/override_command_parser.hpp"

#include <cstdint>
#include <iostream>
#include <string>

namespace {
int failures = 0;
void check(bool ok, const char* label) {
  if (!ok) { ++failures; std::cerr << "FAIL: " << label << '\n'; }
}
}

int main() {
  using namespace mtb::ai::override_v1;
  constexpr std::uint64_t now = 5000;
  const std::string valid =
      "# user request\n"
      "mode=Temporary\n"
      "task=learn-restir\n"
      "scope=LearningApproval\n"
      "reason=Research formulas, references and candidate implementations\n"
      "duration_ms=60000\n";
  auto parsed = parse_override_command(valid, RequestSource::TextFile, now);
  check(parsed.ok(), "Valid TXT command parses");
  check(parsed.request.source == RequestSource::TextFile, "Source is supplied by trusted caller, not file text");
  check(parsed.request.boundary == BoundaryClass::MtbOwnedWorkflow &&
        parsed.request.explicit_scope, "Scope maps to a bounded MTB-owned workflow proposal");
  check(parsed.request.duration_ms == 60000 && parsed.request.now_ms == now,
        "Duration and monotonic time are assigned");

  UserOverridePolicy policy;
  policy.set_mode(OverrideMode::Temporary);
  check(policy.evaluate(parsed.request, {}).code == DecisionCode::DeniedNotConfirmed,
        "Parsed TXT cannot authorise itself without trusted UI confirmation");
  AuthorizationContext trusted_ui{true, false};
  check(policy.evaluate(parsed.request, {}, trusted_ui).granted,
        "Trusted UI confirmation allows eligible task-scoped proposal");

  const auto chat = parse_override_command(
      "mode=Selective\ntask=chat-learn\nscope=LearningApproval\nreason=Learn this topic\n",
      RequestSource::Chat, now);
  check(chat.ok() && chat.request.source == RequestSource::Chat,
        "Chat and TXT use the same strict parser with trusted source attribution");

  check(parse_override_command("", RequestSource::Chat, now).error == ParseError::EmptyInput,
        "Empty input rejected");
  check(parse_override_command(std::string(kMaxCommandBytes + 1, 'x'), RequestSource::Chat, now).error ==
            ParseError::InputTooLarge, "Oversized input rejected");
  check(parse_override_command("mode=Selective\nmode=Advanced\ntask=x\nscope=LearningApproval\nreason=y",
                               RequestSource::Chat, now).error == ParseError::DuplicateField,
        "Duplicate keys rejected");
  check(parse_override_command("mode=Selective\ntask=x\nscope=LearningApproval\nreason=y\nconfirmed=true",
                               RequestSource::Chat, now).error == ParseError::UnknownField,
        "TXT cannot inject confirmation or owner authority");
  check(parse_override_command("mode=Selective\ntask=x\nscope=LearningApproval\nreason=y\nbypass=all",
                               RequestSource::Chat, now).error == ParseError::UnknownField,
        "Unknown universal bypass directives rejected");
  check(parse_override_command("mode=Temporary\ntask=x\nscope=LearningApproval\nreason=y",
                               RequestSource::Chat, now).error == ParseError::InvalidDuration,
        "Temporary mode requires an explicit duration");
  check(parse_override_command("mode=Temporary\ntask=x\nscope=LearningApproval\nreason=y\nduration_ms=86400001",
                               RequestSource::Chat, now).error == ParseError::InvalidDuration,
        "Duration above 24 hours rejected");
  check(parse_override_command("mode=Selective\ntask=x\nscope=NoSuchScope\nreason=y",
                               RequestSource::Chat, now).error == ParseError::InvalidValue,
        "Unknown scope rejected");
  check(parse_override_command("mode=Selective\ntask=x\nscope=LearningApproval\nreason=y\nextra",
                               RequestSource::Chat, now).error == ParseError::MalformedLine,
        "Malformed line rejected");
  check(parse_override_command("mode=Selective\ntask=x\nscope=ProjectOwnedProtection\nreason=y",
                               RequestSource::Chat, now).request.boundary ==
            BoundaryClass::UserOwnedProjectProtection,
        "Project-owned protection maps to owner-authorized boundary");
  check(parse_override_command("mode=Selective\ntask=x\nscope=ExternalDataDisclosure\nreason=y",
                               RequestSource::Chat, now).request.boundary ==
            BoundaryClass::ExternalConnectivity,
        "External disclosure maps to separately consented external boundary");

  std::cout << "override_command_parser_test: " << (failures == 0 ? "PASS" : "FAIL")
            << " (" << failures << " failures)\n";
  return failures == 0 ? 0 : 1;
}
