// Copyright 2026 MTBSTUDIOX.
#include "mtb_ryzen_ai_provider_preflight.hpp"

#include <algorithm>
#if defined(MTB_ENABLE_ONNX_CPU) && MTB_ENABLE_ONNX_CPU
#include <onnxruntime_cxx_api.h>
#endif

namespace mtb::npu {

RuntimeProviderInventory probe_runtime_providers() noexcept {
#if defined(MTB_ENABLE_ONNX_CPU) && MTB_ENABLE_ONNX_CPU
    try {
        RuntimeProviderInventory result;
        result.runtime_version = Ort::GetVersionString();
        result.providers = Ort::GetAvailableProviders();
        if (result.runtime_version.empty() || result.providers.empty() ||
            std::any_of(result.providers.begin(), result.providers.end(),
                        [](const std::string& p) { return p.empty(); }))
            return {RuntimeProbeState::QueryFailed, {}, {}};
        result.state = RuntimeProbeState::Queried;
        return result;
    } catch (...) {
        return {RuntimeProbeState::QueryFailed, {}, {}};
    }
#else
    return {};
#endif
}

RyzenPreflight evaluate_ryzen_ai(const RuntimeProviderInventory& inventory,
                               RyzenHardwareEvidence hardware,
                               ModelAdmission model) noexcept {
    if (inventory.state == RuntimeProbeState::BuildDisabled)
        return RyzenPreflight::RuntimeDisabled;
    if (inventory.state != RuntimeProbeState::Queried ||
        inventory.runtime_version.empty() || inventory.providers.empty() ||
        std::any_of(inventory.providers.begin(), inventory.providers.end(),
                    [](const std::string& p) { return p.empty(); }))
        return RyzenPreflight::RuntimeQueryFailed;
    // AMD documents this exact ONNX Runtime EP name for Ryzen AI. A similarly
    // named provider, DirectML, generic GPU or CPU is not an NPU substitute.
    if (std::find(inventory.providers.begin(), inventory.providers.end(),
                  "VitisAIExecutionProvider") == inventory.providers.end())
        return RyzenPreflight::ProviderNotAdvertised;
    if (hardware == RyzenHardwareEvidence::Absent)
        return RyzenPreflight::HardwareAbsent;
    if (hardware != RyzenHardwareEvidence::ConfirmedRyzenAiNpu)
        return RyzenPreflight::HardwareUnknown;
    if (model == ModelAdmission::Rejected) return RyzenPreflight::ModelRejected;
    if (model != ModelAdmission::ApprovedForAttempt) return RyzenPreflight::ModelUnverified;
    return RyzenPreflight::CandidateOnly;
}

RyzenPreflightResult infer_with_ryzen_preflight(
    const RuntimeProviderInventory& inventory, RyzenHardwareEvidence hardware,
    ModelAdmission model, const std::string& approved_model_key,
    const Request& request, const Sessions& sessions,
    const std::vector<std::uint8_t>& input,
    std::vector<std::uint8_t>& destination) noexcept {
    if (model == ModelAdmission::ApprovedForAttempt &&
        (approved_model_key.empty() || approved_model_key != request.concrete.key))
        model = ModelAdmission::Rejected;
    const auto preflight = evaluate_ryzen_ai(inventory, hardware, model);
    Sessions gated = sessions;
    if (preflight != RyzenPreflight::CandidateOnly) gated.npu = nullptr;
    return {preflight, infer(request, gated, input, destination)};
}
} // namespace mtb::npu
