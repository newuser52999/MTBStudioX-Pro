#include "mtbx/hi/resource_telemetry.hpp"
#include <cmath>
#include <chrono>
#include <limits>
#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <psapi.h>
#endif
namespace mtbx::hi::patch18 {
Validation validate(const Sample& sample) {
    const auto fail=[](const char* message){ return Validation{Status::InvalidSample,message}; };
    if(sample.monotonic_time_ns==0u) return fail("monotonic timestamp must be nonzero");
    if(sample.has_process_memory &&
       (sample.process_working_set_bytes>sample.process_peak_working_set_bytes ||
        sample.process_peak_working_set_bytes==0u))
        return fail("process working set must not exceed a nonzero peak working set");
    if(sample.has_system_memory &&
       (sample.system_total_bytes==0u || sample.system_available_bytes>sample.system_total_bytes))
        return fail("system available memory must be within nonzero total memory");
    if(sample.has_gpu_memory) {
        if(sample.gpu_memory_domain==MemoryDomain::Unknown || sample.gpu_memory_total_bytes==0u ||
           sample.gpu_memory_used_bytes>sample.gpu_memory_total_bytes)
            return fail("GPU memory requires a known domain and used <= nonzero total");
    } else if(sample.gpu_memory_domain!=MemoryDomain::Unknown) {
        return fail("GPU memory domain must be Unknown when GPU memory is unavailable");
    }
    if(sample.has_gpu_utilization &&
       (!std::isfinite(sample.gpu_utilization_pct) || sample.gpu_utilization_pct<0.0 ||
        sample.gpu_utilization_pct>100.0))
        return fail("GPU utilization must be finite and in [0,100]");
    if(sample.has_gpu_temperature &&
       (!std::isfinite(sample.gpu_temperature_c) || sample.gpu_temperature_c< -40.0 ||
        sample.gpu_temperature_c>200.0))
        return fail("GPU temperature is outside the accepted sensor range");
    if(sample.has_gpu_power &&
       (!std::isfinite(sample.gpu_power_w) || sample.gpu_power_w<0.0 ||
        sample.gpu_power_w>10000.0))
        return fail("GPU power must be finite and in [0,10000] watts");
    if(!sample.has_process_memory && !sample.has_system_memory && !sample.has_gpu_memory &&
       !sample.has_gpu_utilization && !sample.has_gpu_temperature && !sample.has_gpu_power)
        return fail("sample contains no telemetry measurements");
    return {Status::Ok,"telemetry sample validated"};
}
double system_memory_pressure_pct(const Sample& sample) noexcept {
    if(!sample.has_system_memory || sample.system_total_bytes==0u ||
       sample.system_available_bytes>sample.system_total_bytes) return -1.0;
    const double used=static_cast<double>(sample.system_total_bytes-sample.system_available_bytes);
    return (used/static_cast<double>(sample.system_total_bytes))*100.0;
}
double gpu_memory_pressure_pct(const Sample& sample) noexcept {
    if(!sample.has_gpu_memory || sample.gpu_memory_total_bytes==0u ||
       sample.gpu_memory_used_bytes>sample.gpu_memory_total_bytes) return -1.0;
    return (static_cast<double>(sample.gpu_memory_used_bytes)/
            static_cast<double>(sample.gpu_memory_total_bytes))*100.0;
}
double gpu_memory_headroom_bytes(const Sample& sample) noexcept {
    if(!sample.has_gpu_memory || sample.gpu_memory_used_bytes>sample.gpu_memory_total_bytes) return -1.0;
    return static_cast<double>(sample.gpu_memory_total_bytes-sample.gpu_memory_used_bytes);
}
Status sample_current_process(Sample& out) noexcept {
#if defined(_WIN32)
    PROCESS_MEMORY_COUNTERS_EX counters{};
    counters.cb=static_cast<DWORD>(sizeof(counters));
    if(GetProcessMemoryInfo(GetCurrentProcess(),
        reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&counters),counters.cb)==0)
        return Status::ProviderFailure;
    const auto now=std::chrono::steady_clock::now().time_since_epoch();
    const auto ns=std::chrono::duration_cast<std::chrono::nanoseconds>(now).count();
    if(ns<=0) return Status::ProviderFailure;
    Sample next{};
    next.monotonic_time_ns=static_cast<std::uint64_t>(ns);
    next.provider=Provider::WindowsProcess;
    next.has_process_memory=true;
    next.process_working_set_bytes=static_cast<std::uint64_t>(counters.WorkingSetSize);
    next.process_peak_working_set_bytes=static_cast<std::uint64_t>(counters.PeakWorkingSetSize);
    if(validate(next).status!=Status::Ok) return Status::ProviderFailure;
    out=next;
    return Status::Ok;
#else
    static_cast<void>(out);
    return Status::Unsupported;
#endif
}
} // namespace mtbx::hi::patch18
