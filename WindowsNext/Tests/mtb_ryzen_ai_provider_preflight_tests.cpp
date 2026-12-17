// Copyright 2026 MTBSTUDIOX.
#include "mtb_ryzen_ai_provider_preflight.hpp"
#include "mtb_onnx_cpu_npu_adapter.hpp"
#include "mtb_onnx_artifact_verifier.hpp"

#include <algorithm>
#include <array>
#include <cstring>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace {
using namespace mtb::npu;
using Bytes = std::vector<std::uint8_t>;
int checks = 0, failures = 0;
#define CHECK(...) do { ++checks; if (!(__VA_ARGS__)) { ++failures; \
    std::cerr << "FAIL " << __LINE__ << ": " << #__VA_ARGS__ << '\n'; } } while(false)

void policy() {
    const auto hw = RyzenHardwareEvidence::ConfirmedRyzenAiNpu;
    const auto model = ModelAdmission::ApprovedForAttempt;
    RuntimeProviderInventory inventory{};
    CHECK(evaluate_ryzen_ai(inventory, hw, model) == RyzenPreflight::RuntimeDisabled);
    inventory.state = RuntimeProbeState::QueryFailed;
    CHECK(evaluate_ryzen_ai(inventory, hw, model) == RyzenPreflight::RuntimeQueryFailed);
    inventory.state = RuntimeProbeState::Queried;
    CHECK(evaluate_ryzen_ai(inventory, hw, model) == RyzenPreflight::RuntimeQueryFailed);
    inventory.runtime_version = "mock";
    CHECK(evaluate_ryzen_ai(inventory, hw, model) == RyzenPreflight::RuntimeQueryFailed);
    inventory.providers = {"CPUExecutionProvider", "DmlExecutionProvider", "MIGraphXExecutionProvider"};
    CHECK(evaluate_ryzen_ai(inventory, hw, model) == RyzenPreflight::ProviderNotAdvertised);
    inventory.providers.push_back("VitisAIExecutionProvider.fake");
    CHECK(evaluate_ryzen_ai(inventory, hw, model) == RyzenPreflight::ProviderNotAdvertised);
    inventory.providers.push_back("vitisAIExecutionProvider");
    CHECK(evaluate_ryzen_ai(inventory, hw, model) == RyzenPreflight::ProviderNotAdvertised);
    inventory.providers.push_back("VitisAIExecutionProvider");
    CHECK(evaluate_ryzen_ai(inventory, RyzenHardwareEvidence::Unknown, model) == RyzenPreflight::HardwareUnknown);
    CHECK(evaluate_ryzen_ai(inventory, RyzenHardwareEvidence::Absent, model) == RyzenPreflight::HardwareAbsent);
    CHECK(evaluate_ryzen_ai(inventory, hw, ModelAdmission::Rejected) == RyzenPreflight::ModelRejected);
    CHECK(evaluate_ryzen_ai(inventory, hw, ModelAdmission::Unverified) == RyzenPreflight::ModelUnverified);
    CHECK(evaluate_ryzen_ai(inventory, hw, model) == RyzenPreflight::CandidateOnly);
    CHECK(evaluate_ryzen_ai(inventory, static_cast<RyzenHardwareEvidence>(999), model) == RyzenPreflight::HardwareUnknown);
    CHECK(evaluate_ryzen_ai(inventory, hw, static_cast<ModelAdmission>(999)) == RyzenPreflight::ModelUnverified);
    inventory.providers.push_back("");
    CHECK(evaluate_ryzen_ai(inventory, hw, model) == RyzenPreflight::RuntimeQueryFailed);
}

void gated_routes() {
    Model m{"fixture", {"input", Element::UInt8, {2}}, {"output", Element::UInt8, {2}}};
    Request r; r.concrete = m;
    r.allow_cpu_fallback = true;
    int npu_calls = 0, cpu_calls = 0, gpu_calls = 0;
    Session npu{Device::Npu, Availability::Available, true, m, {}};
    // Simulated NPU reports unknown placement and changes staging bytes.
    npu.execute = [&](const Model&, const std::uint8_t*, std::size_t,
                      std::uint8_t* out, std::size_t cap) {
        ++npu_calls; std::fill_n(out, cap, std::uint8_t{99});
        return RunReport{true, Device::Npu, false, m.output, cap};
    };
    Session cpu{Device::Cpu, Availability::Available, true, m, {}};
    cpu.execute = [&](const Model&, const std::uint8_t* in, std::size_t size,
                      std::uint8_t* out, std::size_t cap) {
        ++cpu_calls;
        if (size != cap) return RunReport{};
        for (std::size_t i = 0; i < size; ++i) out[i] = static_cast<std::uint8_t>(in[i] + 1U);
        return RunReport{true, Device::Cpu, true, m.output, cap};
    };
    Session gpu{Device::Gpu, Availability::Available, true, m, {}};
    gpu.execute = [&](const Model&, const std::uint8_t*, std::size_t,
                      std::uint8_t* out, std::size_t cap) {
        ++gpu_calls; std::fill_n(out, cap, std::uint8_t{33});
        return RunReport{true, Device::Gpu, true, m.output, cap};
    };
    RuntimeProviderInventory inventory{RuntimeProbeState::Queried, "mock", {"CPUExecutionProvider"}};
    const auto hw = RyzenHardwareEvidence::ConfirmedRyzenAiNpu;
    const auto model = ModelAdmission::ApprovedForAttempt;
    const Bytes src{3, 8}, old{4}, expected{4, 9};
    Bytes dst = old;
    auto x = infer_with_ryzen_preflight(inventory, hw, model, m.key, r, {&npu, &gpu, &cpu}, src, dst);
    CHECK(x.preflight == RyzenPreflight::ProviderNotAdvertised);
    CHECK(x.inference.executed_on == Device::Cpu && dst == expected);
    CHECK(x.inference.attempts[0] == Attempt::Unavailable && npu_calls == 0 && cpu_calls == 1);
    r.allow_cpu_fallback = false; dst = old;
    x = infer_with_ryzen_preflight(inventory, hw, model, m.key, r, {&npu, &gpu, &cpu}, src, dst);
    CHECK(x.inference.status == Status::NoValidatedExecution && dst == old && cpu_calls == 1);
    r.allow_gpu_fallback = true;
    x = infer_with_ryzen_preflight(inventory, hw, model, m.key, r, {&npu, &gpu, &cpu}, src, dst);
    CHECK(x.inference.executed_on == Device::Gpu && dst == Bytes({33, 33}) && gpu_calls == 1);
    inventory.providers.push_back("VitisAIExecutionProvider");
    r.allow_gpu_fallback = false; r.allow_cpu_fallback = true;
    x = infer_with_ryzen_preflight(inventory, hw, model, m.key, r, {&npu, &gpu, &cpu}, src, dst);
    CHECK(x.preflight == RyzenPreflight::CandidateOnly);
    CHECK(x.inference.attempts[0] == Attempt::PlacementUnconfirmed);
    CHECK(x.inference.executed_on == Device::Cpu && dst == expected && npu_calls == 1 && cpu_calls == 2);
    dst = old;
    x = infer_with_ryzen_preflight(inventory, hw, model, "different-model", r, {&npu, &gpu, &cpu}, src, dst);
    CHECK(x.preflight == RyzenPreflight::ModelRejected && npu_calls == 1);
    CHECK(x.inference.executed_on == Device::Cpu && dst == expected && cpu_calls == 3);
    r.preferred = Device::Cpu;
    x = infer_with_ryzen_preflight(inventory, hw, model, m.key, r, {&npu, &gpu, &cpu}, src, dst);
    CHECK(x.inference.attempts[0] == Attempt::NotTried && npu_calls == 1 && cpu_calls == 4);
}

void live_inventory() {
    const auto inventory = probe_runtime_providers();
#if defined(MTB_ENABLE_ONNX_CPU) && MTB_ENABLE_ONNX_CPU
    CHECK(inventory.state == RuntimeProbeState::Queried);
    CHECK(!inventory.runtime_version.empty());
    CHECK(std::find(inventory.providers.begin(), inventory.providers.end(),
                    "CPUExecutionProvider") != inventory.providers.end());
    const auto decision = evaluate_ryzen_ai(inventory, RyzenHardwareEvidence::Unknown,
                                          ModelAdmission::Unverified);
    CHECK(decision == RyzenPreflight::ProviderNotAdvertised || decision == RyzenPreflight::HardwareUnknown);
    std::cout << "Actual runtime: " << inventory.runtime_version << "; providers:";
    for (const auto& p : inventory.providers) std::cout << ' ' << p;
    std::cout << '\n';
#else
    CHECK(inventory.state == RuntimeProbeState::BuildDisabled);
    CHECK(inventory.runtime_version.empty() && inventory.providers.empty());
    CHECK(evaluate_ryzen_ai(inventory, RyzenHardwareEvidence::ConfirmedRyzenAiNpu,
                          ModelAdmission::ApprovedForAttempt) == RyzenPreflight::RuntimeDisabled);
#endif
}
#if defined(MTB_ENABLE_ONNX_CPU) && MTB_ENABLE_ONNX_CPU && \
    defined(MTB_ENABLE_MODEL_SHA256) && MTB_ENABLE_MODEL_SHA256
// Project-owned original 103-byte ONNX Neg fixture inherited from #88.
constexpr std::array<std::uint8_t, 103> fixture{
    0x08, 0x08, 0x12, 0x0a, 0x4d, 0x54, 0x42, 0x53, 0x54, 0x55, 0x44, 0x49,
    0x4f, 0x58, 0x3a, 0x53, 0x0a, 0x14, 0x0a, 0x05, 0x69, 0x6e, 0x70, 0x75,
    0x74, 0x12, 0x06, 0x6f, 0x75, 0x74, 0x70, 0x75, 0x74, 0x22, 0x03, 0x4e,
    0x65, 0x67, 0x12, 0x08, 0x6d, 0x74, 0x62, 0x5f, 0x74, 0x65, 0x73, 0x74,
    0x5a, 0x17, 0x0a, 0x05, 0x69, 0x6e, 0x70, 0x75, 0x74, 0x12, 0x0e, 0x0a,
    0x0c, 0x08, 0x01, 0x12, 0x08, 0x0a, 0x02, 0x08, 0x02, 0x0a, 0x02, 0x08,
    0x02, 0x62, 0x18, 0x0a, 0x06, 0x6f, 0x75, 0x74, 0x70, 0x75, 0x74, 0x12,
    0x0e, 0x0a, 0x0c, 0x08, 0x01, 0x12, 0x08, 0x0a, 0x02, 0x08, 0x02, 0x0a,
    0x02, 0x08, 0x02, 0x42, 0x02, 0x10, 0x0d,
};
constexpr const char* fixture_sha =
    "085af629eb9a840204388a3fc291c34e7735c2c90f7c8e8ccc177b31ea35d39c";


void live_cpu_gate(const std::filesystem::path& dir) {
    std::filesystem::create_directories(dir);
    const auto file = dir / "preflight_neg.onnx";
    {
        std::ofstream f(file, std::ios::binary | std::ios::trunc);
        f.write(reinterpret_cast<const char*>(fixture.data()),
                static_cast<std::streamsize>(fixture.size()));
        if (!f) throw std::runtime_error("fixture write failed");
    }
    ApprovedOnnxArtifact a{"gate-fixture", fixture_sha, fixture.size(), true, true, true, true, true};
    auto approval = make_approved_onnx_verifier(a);
    CHECK(approval.status == ArtifactVerifierStatus::Ready && approval.verify);
    OnnxCpuLoadOptions o;
    o.model_key = a.model_key; o.model_path = file; o.intra_op_threads = 1;
    o.max_model_bytes = fixture.size(); o.verify_artifact = approval.verify;
    std::string error;
    auto cpu = create_onnx_cpu_session(o, &error);
    CHECK(cpu.initialized && cpu.execute && error.empty());
    if (!cpu.initialized) { std::cerr << error << '\n'; return; }
    Request r;
    r.concrete = cpu.metadata;
    r.allow_cpu_fallback = true;
    const std::array<float, 4> values{1, -2, 3, -4}, neg{-1, 2, -3, 4};
    Bytes input(sizeof(values)), expected(sizeof(neg)), dest{0xA5};
    std::memcpy(input.data(), values.data(), input.size());
    std::memcpy(expected.data(), neg.data(), expected.size());
    const auto inventory = probe_runtime_providers();
    auto result = infer_with_ryzen_preflight(inventory, RyzenHardwareEvidence::Unknown,
        ModelAdmission::ApprovedForAttempt, a.model_key, r, {nullptr, nullptr, &cpu}, input, dest);
    CHECK(result.preflight != RyzenPreflight::CandidateOnly);
    CHECK(result.inference.status == Status::Succeeded && result.inference.executed_on == Device::Cpu);
    CHECK(result.inference.attempts[0] == Attempt::Unavailable && dest == expected);
    r.allow_cpu_fallback = false; dest = {0xA5};
    result = infer_with_ryzen_preflight(inventory, RyzenHardwareEvidence::Unknown,
        ModelAdmission::ApprovedForAttempt, a.model_key, r, {nullptr, nullptr, &cpu}, input, dest);
    CHECK(result.inference.status == Status::NoValidatedExecution && dest == Bytes({0xA5}));
}
#endif
} // namespace

int main(int argc, char** argv) {
    policy();
    gated_routes();
    live_inventory();
#if defined(MTB_ENABLE_ONNX_CPU) && MTB_ENABLE_ONNX_CPU && \
    defined(MTB_ENABLE_MODEL_SHA256) && MTB_ENABLE_MODEL_SHA256
    if (argc != 2) return 2;
    try { live_cpu_gate(argv[1]); }
    catch (const std::exception& e) { std::cerr << e.what() << '\n'; return 2; }
#else
    (void)argc; (void)argv;
#endif
    std::cout << "Ryzen AI preflight checks: " << checks - failures << '/' << checks << '\n';
    return failures ? 1 : 0;
}
