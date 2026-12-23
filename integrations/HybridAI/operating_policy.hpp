// MTBStudioX Pro — explicit operating modes and external-access policy.
// C++20, dependency-free. This is policy only: it performs no network or inference calls.
// Internet research permission is separate from permission to disclose project data.
#pragma once

#include <cstdint>

namespace mtb::ai {

enum class OperatingMode : std::uint8_t {
    LocalNative = 0, // Native MTB algorithms; no local model required.
    LocalAI = 1,     // Local model assistance.
    Hybrid = 2       // Native algorithms and local model assistance together.
};

struct AccessSettings final {
    OperatingMode mode = OperatingMode::LocalNative;
    bool internet_research_enabled = false;
    bool remote_ai_enabled = false;
    bool external_data_transfer_enabled = false;
    bool paid_services_enabled = false;
};

struct TaskAccessRequest final {
    bool requests_web_research = false;
    bool requests_remote_ai = false;
    bool contains_private_project_data = false;
    bool requests_paid_service = false;
};

enum class AccessDenial : std::uint8_t {
    None = 0,
    InvalidMode,
    InternetDisabled,
    RemoteAIUnavailable,
    PrivateDataNotAuthorized,
    PaidServiceNotAuthorized
};

struct AccessDecision final {
    bool use_native_algorithms = false;
    bool use_local_ai = false;
    bool may_research_web = false;
    bool may_call_remote_ai = false;
    AccessDenial web_denial = AccessDenial::None;
    AccessDenial remote_ai_denial = AccessDenial::None;
};

[[nodiscard]] constexpr bool valid_mode(OperatingMode mode) noexcept {
    return mode == OperatingMode::LocalNative ||
           mode == OperatingMode::LocalAI ||
           mode == OperatingMode::Hybrid;
}

[[nodiscard]] constexpr AccessDecision evaluate_access(
    const AccessSettings& settings,
    const TaskAccessRequest& request) noexcept {
    AccessDecision result{};

    if (!valid_mode(settings.mode)) {
        result.web_denial = request.requests_web_research
            ? AccessDenial::InvalidMode : AccessDenial::None;
        result.remote_ai_denial = request.requests_remote_ai
            ? AccessDenial::InvalidMode : AccessDenial::None;
        return result;
    }

    result.use_native_algorithms =
        settings.mode == OperatingMode::LocalNative ||
        settings.mode == OperatingMode::Hybrid;
    result.use_local_ai =
        settings.mode == OperatingMode::LocalAI ||
        settings.mode == OperatingMode::Hybrid;

    if (request.requests_web_research) {
        if (!settings.internet_research_enabled) {
            result.web_denial = AccessDenial::InternetDisabled;
        } else if (request.contains_private_project_data &&
                   !settings.external_data_transfer_enabled) {
            result.web_denial = AccessDenial::PrivateDataNotAuthorized;
        } else {
            result.may_research_web = true;
        }
    }

    if (request.requests_remote_ai) {
        if (!settings.remote_ai_enabled || !settings.internet_research_enabled) {
            result.remote_ai_denial = AccessDenial::RemoteAIUnavailable;
        } else if (request.contains_private_project_data &&
                   !settings.external_data_transfer_enabled) {
            result.remote_ai_denial = AccessDenial::PrivateDataNotAuthorized;
        } else if (request.requests_paid_service &&
                   !settings.paid_services_enabled) {
            result.remote_ai_denial = AccessDenial::PaidServiceNotAuthorized;
        } else {
            result.may_call_remote_ai = true;
        }
    }

    return result;
}

} // namespace mtb::ai
