#pragma once
#include <cstdint>
#include <string>
namespace mtbx::hi::patch18 {
enum class Status : std::uint8_t { Ok=0, InvalidSample, Unsupported, ProviderFailure };
enum class MemoryDomain : std::uint8_t { Unknown=0, SystemShared, UnifiedUma, DedicatedVram };
enum class Provider : std::uint8_t { External=0, WindowsProcess };
struct Sample {
    std::uint64_t monotonic_time_ns{0u};
    Provider provider{Provider::External};
    MemoryDomain gpu_memory_domain{MemoryDomain::Unknown};
    bool has_process_memory{false};
    std::uint64_t process_working_set_bytes{0u};
    std::uint64_t process_peak_working_set_bytes{0u};
    bool has_system_memory{false};
    std::uint64_t system_available_bytes{0u};
    std::uint64_t system_total_bytes{0u};
    bool has_gpu_memory{false};
    std::uint64_t gpu_memory_used_bytes{0u};
    std::uint64_t gpu_memory_total_bytes{0u};
    bool has_gpu_utilization{false};
    double gpu_utilization_pct{0.0};
    bool has_gpu_temperature{false};
    double gpu_temperature_c{0.0};
    bool has_gpu_power{false};
    double gpu_power_w{0.0};
};
struct Validation {
    Status status{Status::InvalidSample};
    std::string explanation;
};
[[nodiscard]] Validation validate(const Sample& sample);
[[nodiscard]] double system_memory_pressure_pct(const Sample& sample) noexcept;
[[nodiscard]] double gpu_memory_pressure_pct(const Sample& sample) noexcept;
[[nodiscard]] double gpu_memory_headroom_bytes(const Sample& sample) noexcept;
[[nodiscard]] Status sample_current_process(Sample& out) noexcept;
} // namespace mtbx::hi::patch18
