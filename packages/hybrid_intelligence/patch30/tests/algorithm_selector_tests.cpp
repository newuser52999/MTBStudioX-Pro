#include "mtbx/hi/algorithm_selector.hpp"
#include <iostream>
#include <vector>
using namespace mtbx::hi::selector;
static BenchmarkEvidence item(std::string id,Backend b,double ms,std::uint64_t memory) {
 return {std::move(id),b,ms,0.95,memory,10u,900u,true,true};
}
int main() {
 RuntimeCapabilities c{}; c.cpu_available=true; c.amd_hip_wave32_available=true;
 c.amd_hip_wave64_available=false; c.require_determinism=true;
 c.max_algorithm_memory_bytes=1'000'000u; c.now_ns=1'000u; c.max_evidence_age_ns=500u;
 auto good=item("cpu-fast",Backend::Cpu,2.0,200'000u);
 if(!evaluate(good,c).eligible) return 1;
 auto unsupported=item("wave64",Backend::AmdHipWave64,0.5,100'000u);
 if(evaluate(unsupported,c).reason!=RejectReason::UnsupportedBackend) return 2;
 auto few=good; few.sample_count=2u;
 if(evaluate(few,c).reason!=RejectReason::InsufficientSamples) return 3;
 auto stale=good; stale.measured_at_ns=100u;
 if(evaluate(stale,c).reason!=RejectReason::StaleEvidence) return 4;
 auto future=good; future.measured_at_ns=1100u;
 if(evaluate(future,c).reason!=RejectReason::StaleEvidence) return 5;
 auto bad=good; bad.correctness_passed=false;
 if(evaluate(bad,c).reason!=RejectReason::FailedCorrectness) return 6;
 auto nondet=good; nondet.deterministic=false;
 if(evaluate(nondet,c).reason!=RejectReason::NonDeterministic) return 7;
 auto lowq=good; lowq.quality_score=0.4;
 c.min_quality_score=0.8;
 if(evaluate(lowq,c).reason!=RejectReason::QualityTooLow) return 8;
 c.min_quality_score=0.0;
 auto mem=good; mem.estimated_peak_memory_bytes=2'000'000u;
 if(evaluate(mem,c).reason!=RejectReason::MemoryBudgetExceeded) return 9;
 auto invalid=good; invalid.p95_latency_ms=0.0;
 if(evaluate(invalid,c).reason!=RejectReason::InvalidMeasurement) return 10;
 auto noid=good; noid.algorithm_id.clear();
 if(evaluate(noid,c).reason!=RejectReason::EmptyId) return 11;
 auto faster=item("hip32",Backend::AmdHipWave32,1.0,300'000u);
 auto lower_memory=item("cpu-lowmem",Backend::Cpu,1.0,100'000u);
 auto chosen=select({good,faster,lower_memory},c);
 if(!chosen.chosen||chosen.chosen->algorithm_id!="cpu-lowmem") return 12;
 c.amd_hip_wave32_available=false;
 chosen=select({faster,good},c);
 if(!chosen.chosen||chosen.chosen->algorithm_id!="cpu-fast") return 13;
 c.cpu_available=false;
 chosen=select({good},c);
 if(chosen.chosen.has_value()) return 14;
 c.cpu_available=true; c.max_evidence_age_ns=0u;
 auto tie1=item("alpha",Backend::Cpu,1.0,100u);
 auto tie2=item("beta",Backend::Cpu,1.0,100u);
 chosen=select({tie2,tie1},c);
 if(!chosen.chosen||chosen.chosen->algorithm_id!="alpha") return 15;
 std::cout<<"algorithm_selector_tests: 15 checks passed\n";
 return 0;
}
