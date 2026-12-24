#include "mtbx/hi/local_inference_runtime.hpp"
#include <algorithm>

namespace mtbx::hi::patch05 {
bool LocalInferenceRuntime::is_loopback_endpoint(std::string_view url) noexcept {
    return url == "http://127.0.0.1:52625" || url == "http://localhost:52625";
}
RuntimeStatus LocalInferenceRuntime::validate_config(const RuntimeConfig& config) const noexcept {
    if (!config.enabled) return RuntimeStatus::Disabled;
    if (!config.task_approved) return RuntimeStatus::PermissionDenied;
    if (!is_loopback_endpoint(config.base_url)) return RuntimeStatus::InvalidEndpoint;
    if (config.timeout.count() <= 0 || config.timeout > std::chrono::minutes(5))
        return RuntimeStatus::InvalidRequest;
    return RuntimeStatus::Ok;
}
RuntimeResult LocalInferenceRuntime::discover_models(const RuntimeConfig& config) noexcept {
    const RuntimeStatus valid = validate_config(config);
    if (valid != RuntimeStatus::Ok) return RuntimeResult{valid, {}};
    RuntimeResult result = transport_.list_models(config.base_url, config.timeout, kMaxModelCount);
    if (result.models.size() > kMaxModelCount) {
        result.models.clear();
        result.status = RuntimeStatus::ResponseTooLarge;
        return result;
    }
    if (result.status == RuntimeStatus::Ok) {
        for (const ModelInfo& model : result.models) {
            if (model.id.empty()) {
                result.models.clear();
                result.status = RuntimeStatus::TransportError;
                break;
            }
        }
    }
    return result;
}
InferenceResponse LocalInferenceRuntime::run(
    const RuntimeConfig& config, const InferenceRequest& request,
    const std::vector<ModelInfo>& discovered_models,
    const volatile bool* cancellation_flag) noexcept {
    const RuntimeStatus valid = validate_config(config);
    if (valid != RuntimeStatus::Ok) return InferenceResponse{valid, {}, 0u, 0u};
    if (cancellation_flag != nullptr && *cancellation_flag)
        return InferenceResponse{RuntimeStatus::Cancelled, {}, 0u, 0u};
    if (request.model_id.empty() || request.prompt.empty() ||
        request.prompt.size() > kMaxPromptBytes || request.max_output_tokens == 0u ||
        request.max_output_tokens > 32768u)
        return InferenceResponse{RuntimeStatus::InvalidRequest, {}, 0u, 0u};
    const bool known_model = std::any_of(discovered_models.begin(), discovered_models.end(),
        [&request](const ModelInfo& model) { return model.id == request.model_id; });
    if (!known_model) return InferenceResponse{RuntimeStatus::ModelNotFound, {}, 0u, 0u};
    InferenceResponse response = transport_.infer(
        config.base_url, request, config.timeout, kMaxResponseBytes, cancellation_flag);
    if (response.text.size() > kMaxResponseBytes) {
        response.text.clear();
        response.status = RuntimeStatus::ResponseTooLarge;
        response.prompt_tokens = 0u;
        response.output_tokens = 0u;
    }
    return response;
}
const char* to_string(RuntimeStatus status) noexcept {
    switch (status) {
    case RuntimeStatus::Ok: return "ok";
    case RuntimeStatus::Disabled: return "disabled";
    case RuntimeStatus::PermissionDenied: return "permission_denied";
    case RuntimeStatus::InvalidEndpoint: return "invalid_endpoint";
    case RuntimeStatus::ServiceUnavailable: return "service_unavailable";
    case RuntimeStatus::ModelNotFound: return "model_not_found";
    case RuntimeStatus::InvalidRequest: return "invalid_request";
    case RuntimeStatus::Cancelled: return "cancelled";
    case RuntimeStatus::Timeout: return "timeout";
    case RuntimeStatus::TransportError: return "transport_error";
    case RuntimeStatus::ResponseTooLarge: return "response_too_large";
    }
    return "unknown";
}
} // namespace mtbx::hi::patch05
