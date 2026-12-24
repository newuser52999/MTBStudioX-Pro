#pragma once
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>
namespace mtbx::hi::selector {
enum class Backend : std::uint8_t { Cpu, AmdHipWave32, AmdHipWave64 };
struct BenchmarkEvidence {
 std::string algorithm_id;
 Backend backend{Backend::Cpu};
 double p95_latency_ms{0.0};
 double quality_score{0.0};
 std::uint64_t estimated_peak_memory_bytes{0};
 std::uint32_t sample_count{0};
 std::uint64_t measured_at_ns{0};
 bool correctness_passed{false};
 bool deterministic{false};
};
struct RuntimeCapabilities {
 bool cpu_available{true};
 bool amd_hip_wave32_available{false};
 bool amd_hip_wave64_available{false};
 bool require_determinism{true};
 std::uint64_t max_algorithm_memory_bytes{0};
 std::uint64_t now_ns{0};
 std::uint64_t max_evidence_age_ns{0};
 std::uint32_t min_samples{3};
 double min_quality_score{0.0};
};
enum class RejectReason : std::uint8_t {
 None, EmptyId, UnsupportedBackend, InsufficientSamples, StaleEvidence,
 InvalidMeasurement, FailedCorrectness, NonDeterministic, QualityTooLow,
 MemoryBudgetExceeded
};
struct CandidateDecision {
 std::string algorithm_id;
 Backend backend{Backend::Cpu};
 bool eligible{false};
 RejectReason reason{RejectReason::None};
};
struct Selection {
 std::optional<BenchmarkEvidence> chosen;
 std::vector<CandidateDecision> decisions;
};
[[nodiscard]] CandidateDecision evaluate(const BenchmarkEvidence&,const RuntimeCapabilities&) noexcept;
[[nodiscard]] Selection select(const std::vector<BenchmarkEvidence>&,const RuntimeCapabilities&);
} // namespace mtbx::hi::selector
