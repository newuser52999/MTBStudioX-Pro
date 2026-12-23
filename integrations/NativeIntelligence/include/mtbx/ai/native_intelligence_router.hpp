// MTBStudioX Pro — Native Intelligence Engine V1 routing core
// C++20, standard library only. Policy/routing only: no network, model loading,
// credentials, filesystem access, or implicit execution.
#pragma once
#include <cmath>
#include <cstdint>
#include <span>
#include <string_view>

namespace mtbx::ai::native_intelligence {
enum class OperatingMode : std::uint8_t { LocalNative = 0, LocalAI = 1, Hybrid = 2 };
enum class ProviderKind : std::uint8_t { NativeAlgorithm = 0, LocalModel = 1, ExternalApi = 2 };
enum class TaskKind : std::uint8_t { Code = 0, Reasoning, Image, Video, Audio, ThreeD, Game, Movie, BugRepair, Research, Count };
enum class RouteStatus : std::uint8_t { Selected = 0, NativeOnlyNoMatch, NoEligibleProvider, InvalidRequest };
enum class RouteReason : std::uint8_t { NativeFirst = 0, LocalModelSelected, ExternalApiApproved, NativeFallback, NoCapabilityMatch, ResourceBudgetExceeded, QualityThresholdNotMet, LatencyBudgetExceeded, LicenceNotApproved, InternetNotEnabled, PrivateDataNotApproved, PaidApiNotApproved, ModeDisallowsProvider };

inline constexpr std::uint32_t task_bit(TaskKind task) noexcept {
    return task < TaskKind::Count ? (std::uint32_t{1} << static_cast<std::uint8_t>(task)) : 0U;
}

struct TaskRequest {
    TaskKind task = TaskKind::Reasoning;
    OperatingMode mode = OperatingMode::Hybrid;
    std::uint32_t memory_budget_mb = 0;
    std::uint32_t latency_budget_ms = 0;
    float minimum_quality = 0.0F;
    bool internet_enabled = false;
    bool private_data = false;
    bool private_data_external_approved = false;
    bool paid_api_approved = false;
};

struct ProviderDescriptor {
    std::string_view id{};
    ProviderKind kind = ProviderKind::NativeAlgorithm;
    std::uint32_t task_mask = 0;
    std::uint32_t estimated_memory_mb = 0;
    std::uint32_t estimated_latency_ms = 0;
    float evaluated_quality = 0.0F;
    bool enabled = false;
    bool licence_approved = false;
    bool paid_service = false;
};

struct RouteDecision {
    RouteStatus status = RouteStatus::NoEligibleProvider;
    RouteReason reason = RouteReason::NoCapabilityMatch;
    std::string_view provider_id{};
    ProviderKind provider_kind = ProviderKind::NativeAlgorithm;
    std::uint32_t estimated_memory_mb = 0;
    std::uint32_t estimated_latency_ms = 0;
    float evaluated_quality = 0.0F;
    [[nodiscard]] constexpr bool selected() const noexcept { return status == RouteStatus::Selected; }
};

class NativeIntelligenceRouter final {
public:
    [[nodiscard]] RouteDecision choose(const TaskRequest& request,
                                       std::span<const ProviderDescriptor> providers) const noexcept {
        if (request.task >= TaskKind::Count || request.mode > OperatingMode::Hybrid ||
            request.memory_budget_mb == 0 || request.latency_budget_ms == 0 ||
            !std::isfinite(request.minimum_quality) || request.minimum_quality < 0.0F ||
            request.minimum_quality > 100.0F) {
            return {RouteStatus::InvalidRequest, RouteReason::NoCapabilityMatch};
        }

        // LocalAI prefers a local model but retains a deterministic native fallback.
        if (request.mode == OperatingMode::LocalAI) {
            const auto model = find_eligible(request, providers, ProviderKind::LocalModel);
            if (model.selected()) return model;
            const auto native = find_eligible(request, providers, ProviderKind::NativeAlgorithm);
            if (native.selected()) {
                auto fallback = native;
                fallback.reason = RouteReason::NativeFallback;
                return fallback;
            }
            return model;
        }

        const auto native = find_eligible(request, providers, ProviderKind::NativeAlgorithm);
        if (native.selected()) return native;
        if (request.mode == OperatingMode::LocalNative)
            return {RouteStatus::NativeOnlyNoMatch, native.reason};

        const auto local = find_eligible(request, providers, ProviderKind::LocalModel);
        if (local.selected()) return local;
        const auto external = find_eligible(request, providers, ProviderKind::ExternalApi);
        if (external.selected()) return external;
        return external.reason != RouteReason::NoCapabilityMatch ? external : local;
    }

private:
    [[nodiscard]] static RouteDecision find_eligible(const TaskRequest& request,
        std::span<const ProviderDescriptor> providers, ProviderKind required_kind) noexcept {
        RouteReason last_reason = RouteReason::NoCapabilityMatch;
        // Stable input order is intentional: caller orders candidates by measured efficiency.
        for (const auto& provider : providers) {
            if (provider.kind != required_kind || !provider.enabled) continue;
            if ((provider.task_mask & task_bit(request.task)) == 0U) continue;
            if (!provider.licence_approved) { last_reason = RouteReason::LicenceNotApproved; continue; }
            if (provider.estimated_memory_mb > request.memory_budget_mb) { last_reason = RouteReason::ResourceBudgetExceeded; continue; }
            if (provider.estimated_latency_ms > request.latency_budget_ms) { last_reason = RouteReason::LatencyBudgetExceeded; continue; }
            if (!std::isfinite(provider.evaluated_quality) ||
                provider.evaluated_quality < request.minimum_quality ||
                provider.evaluated_quality > 100.0F) { last_reason = RouteReason::QualityThresholdNotMet; continue; }

            if (required_kind == ProviderKind::ExternalApi) {
                if (request.mode != OperatingMode::Hybrid) { last_reason = RouteReason::ModeDisallowsProvider; continue; }
                if (!request.internet_enabled) { last_reason = RouteReason::InternetNotEnabled; continue; }
                if (request.private_data && !request.private_data_external_approved) {
                    last_reason = RouteReason::PrivateDataNotApproved; continue;
                }
                if (provider.paid_service && !request.paid_api_approved) {
                    last_reason = RouteReason::PaidApiNotApproved; continue;
                }
            }

            const auto reason = required_kind == ProviderKind::NativeAlgorithm ? RouteReason::NativeFirst :
                required_kind == ProviderKind::LocalModel ? RouteReason::LocalModelSelected :
                RouteReason::ExternalApiApproved;
            return {RouteStatus::Selected, reason, provider.id, provider.kind,
                    provider.estimated_memory_mb, provider.estimated_latency_ms,
                    provider.evaluated_quality};
        }
        return {RouteStatus::NoEligibleProvider, last_reason};
    }
};
} // namespace mtbx::ai::native_intelligence
