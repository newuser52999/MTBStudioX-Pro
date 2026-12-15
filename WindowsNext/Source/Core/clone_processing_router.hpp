#pragma once

// Local-first processing router for Universal Clone Mode.
// Supports LocalNoAI, LocalAI, Manual, OnlineAI, and HybridAI with strict
// local-first defaults and explicit online consent checks. Zero external API calls.
// C++20, header-only, local-first.

#include "clone_workspace.hpp"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <utility>

namespace mtb::clone {

enum class ExecutionBackendKind : std::uint8_t {
    LocalDeterministicNoAI,
    LocalOnDeviceAI,
    ManualAuthoringPassThrough,
    ApprovedOnlineAI,
    HybridLocalPlusApprovedOnline
};

[[nodiscard]] constexpr std::string_view execution_backend_kind_name(
    const ExecutionBackendKind backend) noexcept
{
    switch (backend) {
    case ExecutionBackendKind::LocalDeterministicNoAI:
        return "LocalDeterministicNoAI";
    case ExecutionBackendKind::LocalOnDeviceAI:
        return "LocalOnDeviceAI";
    case ExecutionBackendKind::ManualAuthoringPassThrough:
        return "ManualAuthoringPassThrough";
    case ExecutionBackendKind::ApprovedOnlineAI:
        return "ApprovedOnlineAI";
    case ExecutionBackendKind::HybridLocalPlusApprovedOnline:
        return "HybridLocalPlusApprovedOnline";
    }
    return "Unknown";
}

enum class ProcessingRouteStatus : std::uint8_t {
    Routed,
    OnlineApprovalRequired,
    LocalModelUnavailable,
    FallbackToLocalNoAI,
    ProviderFailed
};

struct ProcessingTaskRequest {
    Component component = Component::Code;
    std::string relative_path{};
    std::string prompt{};
    std::uint64_t source_bytes = 0U;
    bool is_licence_or_notice = false;
};

struct ProcessingTaskOutput {
    bool succeeded = true;
    ExecutionBackendKind backend_used =
        ExecutionBackendKind::LocalDeterministicNoAI;
    std::string generated_summary{};
    std::string manual_todo_note{};
    std::uint64_t estimated_output_bytes = 0U;
};

using ComponentProcessorFn =
    std::function<ProcessingTaskOutput(const ProcessingTaskRequest&)>;

struct ProcessingRouterConfig {
    bool default_to_local_no_ai_if_local_model_missing = false;
    bool prefer_local_over_online_for_hybrid = true;
    ComponentProcessorFn local_no_ai_handler{};
    ComponentProcessorFn local_ai_handler{};
    ComponentProcessorFn manual_handler{};
    ComponentProcessorFn online_ai_handler{};
};

struct ProcessingRouteDecision {
    ProcessingRouteStatus status = ProcessingRouteStatus::Routed;
    ExecutionBackendKind selected_backend =
        ExecutionBackendKind::LocalDeterministicNoAI;
    bool used_online = false;
    bool used_fallback = false;
};

class CloneProcessingRouter final {
public:
    explicit CloneProcessingRouter(ProcessingRouterConfig config = {}) noexcept
        : config_(std::move(config))
    {
    }

    [[nodiscard]] ProcessingRouteDecision resolve_route(
        const ProcessingPolicy& policy,
        const bool is_licence_or_notice = false) const noexcept
    {
        ProcessingRouteDecision decision;
        if (is_licence_or_notice) {
            decision.status = ProcessingRouteStatus::Routed;
            decision.selected_backend =
                ExecutionBackendKind::LocalDeterministicNoAI;
            return decision;
        }

        switch (policy.mode) {
        case ProcessingMode::LocalNoAI:
            decision.status = ProcessingRouteStatus::Routed;
            decision.selected_backend =
                ExecutionBackendKind::LocalDeterministicNoAI;
            return decision;

        case ProcessingMode::Manual:
            decision.status = ProcessingRouteStatus::Routed;
            decision.selected_backend =
                ExecutionBackendKind::ManualAuthoringPassThrough;
            return decision;

        case ProcessingMode::LocalAI:
            if (policy.local_model_available) {
                decision.status = ProcessingRouteStatus::Routed;
                decision.selected_backend =
                    ExecutionBackendKind::LocalOnDeviceAI;
                return decision;
            }
            if (config_.default_to_local_no_ai_if_local_model_missing) {
                decision.status = ProcessingRouteStatus::FallbackToLocalNoAI;
                decision.selected_backend =
                    ExecutionBackendKind::LocalDeterministicNoAI;
                decision.used_fallback = true;
                return decision;
            }
            decision.status = ProcessingRouteStatus::LocalModelUnavailable;
            return decision;

        case ProcessingMode::OnlineAI:
            if (!policy.online_approved) {
                decision.status = ProcessingRouteStatus::OnlineApprovalRequired;
                return decision;
            }
            decision.status = ProcessingRouteStatus::Routed;
            decision.selected_backend = ExecutionBackendKind::ApprovedOnlineAI;
            decision.used_online = true;
            return decision;

        case ProcessingMode::HybridAI:
            if (!policy.online_approved) {
                decision.status = ProcessingRouteStatus::OnlineApprovalRequired;
                return decision;
            }
            if (!policy.local_model_available) {
                if (config_.default_to_local_no_ai_if_local_model_missing) {
                    decision.status = ProcessingRouteStatus::FallbackToLocalNoAI;
                    decision.selected_backend =
                        ExecutionBackendKind::LocalDeterministicNoAI;
                    decision.used_fallback = true;
                    return decision;
                }
                decision.status = ProcessingRouteStatus::LocalModelUnavailable;
                return decision;
            }
            decision.status = ProcessingRouteStatus::Routed;
            decision.selected_backend =
                config_.prefer_local_over_online_for_hybrid
                    ? ExecutionBackendKind::HybridLocalPlusApprovedOnline
                    : ExecutionBackendKind::ApprovedOnlineAI;
            decision.used_online = true;
            return decision;
        }
        decision.status = ProcessingRouteStatus::LocalModelUnavailable;
        return decision;
    }

    [[nodiscard]] ProcessingTaskOutput execute_task(
        const ProcessingPolicy& policy,
        const ProcessingTaskRequest& request) const
    {
        const ProcessingRouteDecision decision = resolve_route(
            policy, request.is_licence_or_notice);

        if (decision.status != ProcessingRouteStatus::Routed &&
            decision.status != ProcessingRouteStatus::FallbackToLocalNoAI)
        {
            ProcessingTaskOutput err;
            err.succeeded = false;
            err.backend_used = decision.selected_backend;
            err.generated_summary =
                decision.status == ProcessingRouteStatus::OnlineApprovalRequired
                    ? "Online processing denied without explicit approval."
                    : "Local AI model unavailable for selected mode.";
            return err;
        }

        if (request.is_licence_or_notice) {
            return built_in_deterministic_task(request, ExecutionBackendKind::LocalDeterministicNoAI);
        }
        const ComponentProcessorFn* custom = nullptr;
        switch (decision.selected_backend) {
        case ExecutionBackendKind::LocalDeterministicNoAI:
            custom = config_.local_no_ai_handler
                ? &config_.local_no_ai_handler
                : nullptr;
            break;
        case ExecutionBackendKind::LocalOnDeviceAI:
            custom = config_.local_ai_handler
                ? &config_.local_ai_handler
                : nullptr;
            break;
        case ExecutionBackendKind::ManualAuthoringPassThrough:
            custom = config_.manual_handler
                ? &config_.manual_handler
                : nullptr;
            break;
        case ExecutionBackendKind::ApprovedOnlineAI:
            custom = config_.online_ai_handler
                ? &config_.online_ai_handler
                : nullptr;
            break;
        case ExecutionBackendKind::HybridLocalPlusApprovedOnline:
            if (config_.local_ai_handler) {
                ProcessingTaskOutput local_out = invoke_safe(
                    config_.local_ai_handler,
                    request,
                    ExecutionBackendKind::LocalOnDeviceAI);
                if (local_out.succeeded || !policy.online_approved || !config_.online_ai_handler) {
                    return local_out;
                }
                return invoke_safe(config_.online_ai_handler, request,
                                   ExecutionBackendKind::ApprovedOnlineAI);
            }
            custom = config_.online_ai_handler
                ? &config_.online_ai_handler
                : nullptr;
            break;
        }

        if (custom != nullptr) {
            return invoke_safe(*custom, request, decision.selected_backend);
        }

        if (decision.selected_backend != ExecutionBackendKind::ManualAuthoringPassThrough) {
            ProcessingTaskOutput err;
            err.succeeded = false;
            err.backend_used = decision.selected_backend;
            err.generated_summary = "No component processor registered.";
            return err;
        }
        return built_in_deterministic_task(request, decision.selected_backend);
    }

    [[nodiscard]] static ProcessingPolicy local_first_default_policy(
        const bool local_model_available = false) noexcept
    {
        ProcessingPolicy policy;
        policy.local_model_available = local_model_available;
        policy.online_approved = false;
        policy.mode = local_model_available
            ? ProcessingMode::LocalAI
            : ProcessingMode::LocalNoAI;
        return policy;
    }

private:
    [[nodiscard]] static ProcessingTaskOutput invoke_safe(
        const ComponentProcessorFn& fn,
        const ProcessingTaskRequest& req,
        const ExecutionBackendKind backend)
    {
        try {
            ProcessingTaskOutput out = fn(req);
            out.backend_used = backend;
            return out;
        } catch (...) {
            ProcessingTaskOutput fail;
            fail.succeeded = false;
            fail.backend_used = backend;
            fail.generated_summary = "Component processor threw an exception.";
            return fail;
        }
    }

    [[nodiscard]] static ProcessingTaskOutput built_in_deterministic_task(
        const ProcessingTaskRequest& req,
        const ExecutionBackendKind backend)
    {
        ProcessingTaskOutput out;
        out.succeeded = true;
        out.backend_used = backend;
        out.estimated_output_bytes =
            req.source_bytes > 0U ? req.source_bytes : 256U;
        if (req.is_licence_or_notice) {
            out.generated_summary =
                "Notice excluded from transformation; verbatim export required.";
            return out;
        }
        const std::string_view cname = component_name(req.component);
        switch (backend) {
        case ExecutionBackendKind::LocalDeterministicNoAI:
            out.generated_summary =
                "Local no-AI clean-room structural clone for " +
                std::string(cname);
            break;
        case ExecutionBackendKind::LocalOnDeviceAI:
            out.generated_summary =
                "Local on-device AI adaptation for " + std::string(cname);
            break;
        case ExecutionBackendKind::ManualAuthoringPassThrough:
            out.generated_summary =
                "Manual editing slot prepared for " + std::string(cname);
            out.manual_todo_note =
                "Awaiting creator manual customization of " + req.relative_path;
            break;
        case ExecutionBackendKind::ApprovedOnlineAI:
            out.generated_summary =
                "Approved online AI synthesis descriptor for " +
                std::string(cname);
            break;
        case ExecutionBackendKind::HybridLocalPlusApprovedOnline:
            out.generated_summary =
                "Hybrid local-first + approved online refinement for " +
                std::string(cname);
            break;
        }
        return out;
    }

    ProcessingRouterConfig config_{};
};

} // namespace mtb::clone