#pragma once
#include <cstdint>
namespace mtbx::hi::windows_job {
struct Limits {
 std::uint64_t process_memory_bytes{512ull*1024ull*1024ull};
 std::uint64_t job_memory_bytes{1024ull*1024ull*1024ull};
 std::uint64_t process_user_time_100ns{300ull*1000ull*1000ull};
 std::uint32_t active_process_limit{1u};
 std::uint32_t cpu_rate_percent{100u};
};
enum class Status : unsigned char {
 Ok, InvalidLimits, CreateFailed, ConfigureFailed, QueryFailed,
 AssignFailed, TerminateFailed, PlatformUnsupported
};
class JobController final {
public:
 JobController() noexcept = default;
 ~JobController() noexcept;
 JobController(const JobController&)=delete;
 JobController& operator=(const JobController&)=delete;
 JobController(JobController&& other) noexcept;
 JobController& operator=(JobController&& other) noexcept;
 [[nodiscard]] Status create(const Limits& limits) noexcept;
 // The process must be created suspended before assignment and resumed only after this succeeds.
 [[nodiscard]] Status assign_suspended_process(void* process_handle) noexcept;
 [[nodiscard]] Status terminate(std::uint32_t exit_code) noexcept;
 [[nodiscard]] bool valid() const noexcept;
 [[nodiscard]] Status query(Limits& limits) const noexcept;
private:
 void* handle_{nullptr};
};
[[nodiscard]] bool validate_limits(const Limits& limits) noexcept;
[[nodiscard]] const char* status_name(Status) noexcept;
}
