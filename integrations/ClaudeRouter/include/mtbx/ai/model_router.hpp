// MTBStudioX Pro: optional, provider-agnostic model selection policy.
// No network, secrets, or third-party API code in this module.
#pragma once
#include <array>
#include <cmath>
#include <string_view>
#include <cstddef>
#include <stdexcept>
#include <string>
#include <utility>
namespace mtbx::ai {
enum class RoutingReason {
    Disabled, Primary, ExplicitFallback, QuotaExhausted, MissingAuthorization, InvalidSettings
};
struct RoutingSettings {
    bool enabled = false;
    bool authorized = false;
    bool allow_paid_requests = false;
    bool fallback_enabled = false;
    std::string primary_model = "claude-opus-5-6";
    std::string fallback_model = "claude-sonnet-5-6";
    double fallback_at_quota_percent = 10.0;
};
struct RoutingChoice {
    RoutingReason reason = RoutingReason::Disabled;
    std::string model;
    bool ready = false;
};
struct ModelInfo { std::string_view id, name; };
inline constexpr std::array<ModelInfo, 5> models{{
    {"claude-opus-5-6", "Claude Opus 5.6"},
    {"claude-sonnet-5-6", "Claude Sonnet 5.6"},
    {"claude-haiku-5-5", "Claude Haiku 5.5"},
    {"claude-opus-5-5", "Claude Opus 5.5"},
    {"claude-sonnet-5-5", "Claude Sonnet 5.5"},
}};
inline bool valid_model_id(const std::string& id) noexcept {
    for (const auto& model : models) if (model.id == id) return true;
    return false;
}
class ModelRouter final {
    RoutingSettings settings_;
public:
    explicit ModelRouter(RoutingSettings settings = {}) : settings_(std::move(settings)) {}
    RoutingChoice choose(double quota_remaining_pct) const {
        if (!settings_.enabled) return {RoutingReason::Disabled, {}, false};
        if (!settings_.authorized || !settings_.allow_paid_requests)
            return {RoutingReason::MissingAuthorization, {}, false};
        if (!std::isfinite(quota_remaining_pct) || !std::isfinite(settings_.fallback_at_quota_percent) ||
            quota_remaining_pct < 0.0 || quota_remaining_pct > 100.0 ||
            settings_.fallback_at_quota_percent < 0.0 ||
            settings_.fallback_at_quota_percent > 100.0 ||
            !valid_model_id(settings_.primary_model) ||
            !valid_model_id(settings_.fallback_model))
            return {RoutingReason::InvalidSettings, {}, false};
        if (quota_remaining_pct <= settings_.fallback_at_quota_percent) {
            if (!settings_.fallback_enabled)
                return {RoutingReason::QuotaExhausted, {}, false};
            return {RoutingReason::ExplicitFallback, settings_.fallback_model, true};
        }
        return {RoutingReason::Primary, settings_.primary_model, true};
    }
};
struct TokenPricing {
    double input_usd_per_million = 0.0;
    double output_usd_per_million = 0.0;
    double cache_read_usd_per_million = 0.0;
};
inline double estimated_cost_usd(std::size_t input_tokens,
                                 std::size_t output_tokens,
                                 std::size_t cache_read_tokens,
                                 TokenPricing rates) {
    if (!std::isfinite(rates.input_usd_per_million) || !std::isfinite(rates.output_usd_per_million) ||
        !std::isfinite(rates.cache_read_usd_per_million) ||
        rates.input_usd_per_million < 0.0 || rates.output_usd_per_million < 0.0 ||
        rates.cache_read_usd_per_million < 0.0)
        throw std::invalid_argument("token rates must be finite and nonnegative");
    constexpr double million = 1'000'000.0;
    const double cost = (static_cast<double>(input_tokens) / million) * rates.input_usd_per_million +
                        (static_cast<double>(output_tokens) / million) * rates.output_usd_per_million +
                        (static_cast<double>(cache_read_tokens) / million) * rates.cache_read_usd_per_million;
    if (!std::isfinite(cost)) throw std::overflow_error("token cost overflow");
    return cost;
}
} // namespace mtbx::ai
