#include "mtbx/hi/algorithm_selector.hpp"
#include <cmath>
#include <tuple>
namespace mtbx::hi::selector {
namespace {
bool backend_available(Backend b,const RuntimeCapabilities& c) noexcept {
 switch(b) {
  case Backend::Cpu: return c.cpu_available;
  case Backend::AmdHipWave32: return c.amd_hip_wave32_available;
  case Backend::AmdHipWave64: return c.amd_hip_wave64_available;
 }
 return false;
}
}
CandidateDecision evaluate(const BenchmarkEvidence& e,const RuntimeCapabilities& c) noexcept {
 CandidateDecision d{e.algorithm_id,e.backend,false,RejectReason::None};
 if(e.algorithm_id.empty()) d.reason=RejectReason::EmptyId;
 else if(!backend_available(e.backend,c)) d.reason=RejectReason::UnsupportedBackend;
 else if(e.sample_count<c.min_samples) d.reason=RejectReason::InsufficientSamples;
 else if(c.max_evidence_age_ns>0u &&
         (e.measured_at_ns>c.now_ns || c.now_ns-e.measured_at_ns>c.max_evidence_age_ns))
  d.reason=RejectReason::StaleEvidence;
 else if(!std::isfinite(e.p95_latency_ms)||e.p95_latency_ms<=0.0||
         !std::isfinite(e.quality_score)||e.quality_score<0.0||e.quality_score>1.0)
  d.reason=RejectReason::InvalidMeasurement;
 else if(!e.correctness_passed) d.reason=RejectReason::FailedCorrectness;
 else if(c.require_determinism&&!e.deterministic) d.reason=RejectReason::NonDeterministic;
 else if(e.quality_score<c.min_quality_score) d.reason=RejectReason::QualityTooLow;
 else if(c.max_algorithm_memory_bytes>0u &&
         e.estimated_peak_memory_bytes>c.max_algorithm_memory_bytes)
  d.reason=RejectReason::MemoryBudgetExceeded;
 else d.eligible=true;
 return d;
}
Selection select(const std::vector<BenchmarkEvidence>& candidates,const RuntimeCapabilities& caps) {
 Selection result{};
 for(const auto& candidate:candidates) {
  auto decision=evaluate(candidate,caps);
  result.decisions.push_back(decision);
  if(!decision.eligible) continue;
  if(!result.chosen ||
     std::tie(candidate.p95_latency_ms,candidate.estimated_peak_memory_bytes,candidate.algorithm_id,candidate.backend) <
     std::tie(result.chosen->p95_latency_ms,result.chosen->estimated_peak_memory_bytes,
              result.chosen->algorithm_id,result.chosen->backend))
   result.chosen=candidate;
 }
 return result;
}
} // namespace mtbx::hi::selector
