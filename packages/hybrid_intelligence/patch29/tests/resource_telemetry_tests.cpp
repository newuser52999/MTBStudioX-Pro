#include "mtbx/hi/resource_telemetry.hpp"
#include <cstdint>
#include <iostream>
#include <optional>
using namespace mtbx::hi::telemetry;
int main() {
 ResourceBudget b{}; b.max_process_memory_bytes=1'000'000u; b.max_gpu_memory_bytes=500'000u;
 b.max_temperature_c=90.0; b.max_power_watts=100.0;
 ResourceSample s{}; s.cpu_utilization_pct=45.0; s.gpu_utilization_pct=70.0;
 s.process_memory_bytes=500'000u; s.gpu_memory_bytes=200'000u; s.temperature_c=65.0; s.power_watts=55.0;
 auto a=assess(s,b);
 if(a.pressure!=Pressure::WithinBudget||!a.cpu_available||!a.gpu_available||!a.memory_available||!a.gpu_memory_available||!a.thermal_available||!a.power_available) return 1;
 s.process_memory_bytes=950'000u; if(assess(s,b).pressure!=Pressure::NearBudget) return 2;
 s.process_memory_bytes=1'100'000u; if(assess(s,b).pressure!=Pressure::OverBudget) return 3;
 s.cpu_utilization_pct=101.0; if(valid(s)||assess(s,b).pressure!=Pressure::Invalid) return 4;
 s.cpu_utilization_pct.reset(); s.process_memory_bytes.reset(); s.gpu_memory_bytes.reset(); s.temperature_c.reset(); s.power_watts.reset();
 if(assess(s,b).pressure!=Pressure::Unknown) return 5;
 if(assess(s,b,0.0).pressure!=Pressure::Invalid) return 6;
 History h{};
 for(std::uint64_t i=1;i<=300u;++i) { ResourceSample q{}; q.timestamp_ns=i; q.process_memory_bytes=i*1000u; q.gpu_memory_bytes=i*100u; h.push(q); }
 if(h.size()!=kHistoryCapacity) return 7;
 if(!h.newest()||h.newest()->timestamp_ns!=300u) return 8;
 if(!h.newest(255u)||h.newest(255u)->timestamp_ns!=45u) return 9;
 if(h.newest(256u)!=nullptr) return 10;
 if(h.peak_process_memory()!=std::optional<std::uint64_t>(300'000u)) return 11;
 if(h.peak_gpu_memory()!=std::optional<std::uint64_t>(30'000u)) return 12;
 History empty{}; if(empty.peak_process_memory().has_value()) return 13;
 std::cout<<"resource_telemetry_tests: 13 checks passed\n"; return 0;
}
