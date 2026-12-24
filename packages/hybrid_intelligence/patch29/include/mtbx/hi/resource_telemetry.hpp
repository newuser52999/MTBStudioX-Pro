#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
namespace mtbx::hi::telemetry {
inline constexpr std::size_t kHistoryCapacity=256;
struct ResourceSample {
 std::uint64_t timestamp_ns{0};
 std::optional<double> cpu_utilization_pct, gpu_utilization_pct;
 std::optional<std::uint64_t> process_memory_bytes, gpu_memory_bytes;
 std::optional<double> temperature_c, power_watts;
};
struct ResourceBudget {
 std::optional<std::uint64_t> max_process_memory_bytes, max_gpu_memory_bytes;
 std::optional<double> max_temperature_c, max_power_watts;
};
enum class Pressure : std::uint8_t { Unknown, WithinBudget, NearBudget, OverBudget, Invalid };
struct Assessment {
 Pressure pressure{Pressure::Unknown};
 bool cpu_available{false}, gpu_available{false}, memory_available{false};
 bool gpu_memory_available{false}, thermal_available{false}, power_available{false};
};
[[nodiscard]] bool valid(const ResourceSample&) noexcept;
[[nodiscard]] Assessment assess(const ResourceSample&,const ResourceBudget&,double warning_fraction=0.90) noexcept;
class History {
public:
 void push(const ResourceSample&) noexcept;
 [[nodiscard]] std::size_t size() const noexcept { return size_; }
 [[nodiscard]] const ResourceSample* newest(std::size_t age=0) const noexcept;
 [[nodiscard]] std::optional<std::uint64_t> peak_process_memory() const noexcept;
 [[nodiscard]] std::optional<std::uint64_t> peak_gpu_memory() const noexcept;
private:
 std::array<ResourceSample,kHistoryCapacity> samples_{};
 std::size_t next_{0},size_{0};
};
} // namespace mtbx::hi::telemetry
