#include "mtbx/hi/resource_telemetry.hpp"
#include <cmath>
#include <iostream>
using namespace mtbx::hi::patch18;
int main() {
    Sample s{}; s.monotonic_time_ns=1u; s.has_system_memory=true;
    s.system_total_bytes=1000u; s.system_available_bytes=250u;
    s.has_gpu_memory=true; s.gpu_memory_domain=MemoryDomain::UnifiedUma;
    s.gpu_memory_total_bytes=800u; s.gpu_memory_used_bytes=400u;
    s.has_gpu_utilization=true; s.gpu_utilization_pct=72.5;
    s.has_gpu_temperature=true; s.gpu_temperature_c=65.0;
    s.has_gpu_power=true; s.gpu_power_w=35.0;
    if(validate(s).status!=Status::Ok)return 1;
    if(std::abs(system_memory_pressure_pct(s)-75.0)>1e-9)return 2;
    if(std::abs(gpu_memory_pressure_pct(s)-50.0)>1e-9)return 3;
    if(std::abs(gpu_memory_headroom_bytes(s)-400.0)>1e-9)return 4;
    Sample bad=s; bad.monotonic_time_ns=0u;
    if(validate(bad).status!=Status::InvalidSample)return 5;
    bad=s; bad.system_available_bytes=1001u;
    if(validate(bad).status!=Status::InvalidSample)return 6;
    bad=s; bad.gpu_memory_used_bytes=801u;
    if(validate(bad).status!=Status::InvalidSample)return 7;
    bad=s; bad.gpu_memory_domain=MemoryDomain::DedicatedVram; bad.has_gpu_memory=false;
    if(validate(bad).status!=Status::InvalidSample)return 8;
    bad=s; bad.gpu_utilization_pct=101.0;
    if(validate(bad).status!=Status::InvalidSample)return 9;
    bad=s; bad.gpu_utilization_pct=std::nan("");
    if(validate(bad).status!=Status::InvalidSample)return 10;
    bad=s; bad.gpu_temperature_c=201.0;
    if(validate(bad).status!=Status::InvalidSample)return 11;
    bad=s; bad.gpu_power_w=-1.0;
    if(validate(bad).status!=Status::InvalidSample)return 12;
    bad=s; bad.has_gpu_memory=false; bad.gpu_memory_domain=MemoryDomain::Unknown;
    bad.has_gpu_utilization=false; bad.has_gpu_temperature=false; bad.has_gpu_power=false;
    bad.has_system_memory=false; bad.has_process_memory=false;
    if(validate(bad).status!=Status::InvalidSample)return 13;
    if(gpu_memory_pressure_pct(bad)!=-1.0)return 14;
    if(gpu_memory_headroom_bytes(bad)!=-1.0)return 15;
    Sample process{}; const Status provider=sample_current_process(process);
#if defined(_WIN32)
    if(provider==Status::Ok && validate(process).status!=Status::Ok)return 16;
    if(provider!=Status::Ok && provider!=Status::ProviderFailure)return 17;
#else
    if(provider!=Status::Unsupported)return 18;
#endif
    std::cout<<"resource_telemetry_tests: 18 checks passed\\n"; return 0;
}
