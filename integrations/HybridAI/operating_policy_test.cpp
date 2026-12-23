#include "operating_policy.hpp"

#include <cstdlib>

namespace {
using namespace mtb::ai;

bool check(bool value) { return value; }
}

int main() {
    AccessSettings settings{};
    TaskAccessRequest request{};
    request.requests_web_research = true;
    request.requests_remote_ai = true;

    auto decision = evaluate_access(settings, request);
    if (!check(decision.use_native_algorithms && !decision.use_local_ai &&
               !decision.may_research_web && !decision.may_call_remote_ai &&
               decision.web_denial == AccessDenial::InternetDisabled &&
               decision.remote_ai_denial == AccessDenial::RemoteAIUnavailable)) {
        return EXIT_FAILURE;
    }

    settings.mode = OperatingMode::LocalAI;
    decision = evaluate_access(settings, {});
    if (!check(!decision.use_native_algorithms && decision.use_local_ai)) {
        return EXIT_FAILURE;
    }

    settings.mode = OperatingMode::Hybrid;
    decision = evaluate_access(settings, {});
    if (!check(decision.use_native_algorithms && decision.use_local_ai)) {
        return EXIT_FAILURE;
    }

    settings.internet_research_enabled = true;
    decision = evaluate_access(settings, request);
    if (!check(decision.may_research_web &&
               decision.remote_ai_denial == AccessDenial::RemoteAIUnavailable)) {
        return EXIT_FAILURE;
    }

    settings.remote_ai_enabled = true;
    request.contains_private_project_data = true;
    decision = evaluate_access(settings, request);
    if (!check(!decision.may_research_web && !decision.may_call_remote_ai &&
               decision.web_denial == AccessDenial::PrivateDataNotAuthorized &&
               decision.remote_ai_denial == AccessDenial::PrivateDataNotAuthorized)) {
        return EXIT_FAILURE;
    }

    // Explicit data-transfer consent is separate from internet permission.
    settings.external_data_transfer_enabled = true;
    decision = evaluate_access(settings, request);
    if (!check(decision.may_research_web && decision.may_call_remote_ai)) {
        return EXIT_FAILURE;
    }

    request.requests_paid_service = true;
    settings.paid_services_enabled = false;
    decision = evaluate_access(settings, request);
    if (!check(!decision.may_call_remote_ai &&
               decision.remote_ai_denial == AccessDenial::PaidServiceNotAuthorized)) {
        return EXIT_FAILURE;
    }

    settings.paid_services_enabled = true;
    decision = evaluate_access(settings, request);
    if (!check(decision.may_call_remote_ai)) {
        return EXIT_FAILURE;
    }

    settings.mode = static_cast<OperatingMode>(255);
    decision = evaluate_access(settings, request);
    if (!check(!decision.use_native_algorithms && !decision.use_local_ai &&
               !decision.may_research_web && !decision.may_call_remote_ai &&
               decision.web_denial == AccessDenial::InvalidMode &&
               decision.remote_ai_denial == AccessDenial::InvalidMode)) {
        return EXIT_FAILURE;
    }

    return EXIT_SUCCESS;
}
