#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>
namespace mtbx::hi::sandbox {
struct Limits {
 std::uint64_t timeout_ms{30000u};
 std::uint64_t memory_bytes{512u*1024u*1024u};
 std::uint64_t cpu_seconds{30u};
 std::uint64_t file_bytes{64u*1024u*1024u};
 std::uint32_t process_count{32u};
 std::size_t output_bytes{1024u*1024u};
};
struct Request {
 std::string workspace_root;
 std::string working_directory{"."};
 std::string executable_relative_path;
 bool workspace_is_disposable{false};
 std::vector<std::string> arguments;
 Limits limits{};
 bool network_disabled{true};
};
enum class Status : std::uint8_t {
 Completed, InvalidRequest, RuntimeUnavailable, IsolationUnavailable,
 LaunchFailed, TimedOut, ResourceLimitExceeded, OutputLimitExceeded,
 Cancelled, PlatformUnsupported
};
struct Result {
 Status status{Status::InvalidRequest};
 int exit_code{-1};
 std::uint64_t elapsed_ms{0};
 std::string standard_output;
 std::string standard_error;
 std::string message;
};
[[nodiscard]] Result execute(const Request& request);
[[nodiscard]] const char* status_name(Status) noexcept;
}
