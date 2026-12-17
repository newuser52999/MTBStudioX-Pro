// Copyright 2026 MTBSTUDIOX.
// Real runtime provider inventory, not device detection or execution evidence.
#pragma once

#include "mtb_npu_tensor_inference.hpp"
#include <string>
#include <vector>

namespace mtb::npu {

enum class RuntimeProbeState { BuildDisabled, QueryFailed, Queried };
struct RuntimeProviderInventory {
    RuntimeProbeState state{RuntimeProbeState::BuildDisabled};
    std::string runtime_version;
    std::vector<std::string> providers;
};

// Opt in with MTB_ENABLE_ONNX_CPU=1 and a matching ONNX Runtime SDK/library.
// Calls the runtime's actual provider enumeration without creating a model
// session, installing a provider, downloading anything, or claiming placement.
[[nodiscard]] RuntimeProviderInventory probe_runtime_providers() noexcept;

enum class RyzenHardwareEvidence { Unknown, Absent, ConfirmedRyzenAiNpu };
enum class ModelAdmission { Unverified, Rejected, ApprovedForAttempt };
enum class RyzenPreflight {
    RuntimeDisabled, RuntimeQueryFailed, ProviderNotAdvertised,
    HardwareUnknown, HardwareAbsent, ModelUnverified, ModelRejected,
    CandidateOnly
};

// Hardware confirmation must identify the actual AMD Ryzen AI NPU via the
// platform/SDK; generic ML adapter or CPU model name alone is insufficient.
// Model approval refers to the exact authenticated local model and its SDK
// compatibility review. Neither the EP's name nor this policy proves native
// execution, or permits fabricated placement reports.
[[nodiscard]] RyzenPreflight evaluate_ryzen_ai(
    const RuntimeProviderInventory& inventory, RyzenHardwareEvidence hardware,
    ModelAdmission model) noexcept;

struct RyzenPreflightResult {
    RyzenPreflight preflight{RyzenPreflight::RuntimeDisabled};
    Result inference;
};

// Gate the optional NPU route before delegating to the existing transactional
// inference boundary. A CandidateOnly result merely permits trying an already
// initialized session; actual placement must still be reported by that session.
// GPU and CPU routes retain the original caller-controlled fallback policy.
// The approval key must equal request.concrete.key; no substitute model.
[[nodiscard]] RyzenPreflightResult infer_with_ryzen_preflight(
    const RuntimeProviderInventory& inventory, RyzenHardwareEvidence hardware,
    ModelAdmission model, const std::string& approved_model_key,
    const Request& request, const Sessions& sessions,
    const std::vector<std::uint8_t>& input,
    std::vector<std::uint8_t>& destination) noexcept;

} // namespace mtb::npu
