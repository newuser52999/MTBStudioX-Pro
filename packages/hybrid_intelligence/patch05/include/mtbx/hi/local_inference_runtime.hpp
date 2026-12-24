// MTBSTUDIOX PRO | Hybrid Intelligence | P1 local inference boundary
// C++20 contract for an explicitly enabled loopback FastFlowLM-compatible service.
// Network/JSON implementation is injected; this header never opens sockets or downloads models.
#pragma once
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>
namespace mtbx::hi::patch05 {
inline constexpr std::size_t kMaxPromptBytes = 1u * 1024u * 1024u;
inline constexpr std::size_t kMaxModelCount = 256u;
inline constexpr std::size_t kMaxResponseBytes = 4u * 1024u * 1024u;
inline constexpr std::string_view kHealthPath = "/health";
inline constexpr std::string_view kModelsPath = "/v1/models?installed=true";
inline constexpr std::string_view kChatCompletionsPath = "/v1/chat/completions";
enum class RuntimeStatus : std::uint8_t { Ok, Disabled, PermissionDenied, InvalidEndpoint, ServiceUnavailable, ModelNotFound, InvalidRequest, Cancelled, Timeout, TransportError, ResponseTooLarge };
struct RuntimeConfig { bool enabled{false}; bool task_approved{false}; std::string base_url{"http://127.0.0.1:52625"}; std::chrono::milliseconds timeout{30000}; };
struct ModelInfo { std::string id{}; std::string architecture{}; std::uint64_t estimated_memory_bytes{0}; };
struct InferenceRequest { std::string model_id{}; std::string prompt{}; std::uint64_t task_epoch{0}; std::uint64_t max_output_tokens{512}; };
struct InferenceResponse { RuntimeStatus status{RuntimeStatus::TransportError}; std::string text{}; std::uint64_t prompt_tokens{0}; std::uint64_t output_tokens{0}; };
struct RuntimeResult { RuntimeStatus status{RuntimeStatus::ServiceUnavailable}; std::vector<ModelInfo> models{}; [[nodiscard]] bool ok() const noexcept { return status == RuntimeStatus::Ok; } };
// Concrete HTTP implementation must enforce timeout/cancellation while doing I/O,
// cap response bodies before allocation, and only contact the supplied loopback host.
class ILocalInferenceTransport {
public:
    virtual ~ILocalInferenceTransport() = default;
    [[nodiscard]] virtual RuntimeStatus health(std::string_view, std::chrono::milliseconds) noexcept = 0;
    [[nodiscard]] virtual RuntimeResult list_models(std::string_view, std::chrono::milliseconds, std::size_t) noexcept = 0;
    [[nodiscard]] virtual InferenceResponse infer(std::string_view, const InferenceRequest&,
        std::chrono::milliseconds, std::size_t, const std::atomic_bool*) noexcept = 0;
};
class LocalInferenceRuntime final {
public:
    explicit LocalInferenceRuntime(ILocalInferenceTransport& transport) noexcept : transport_(transport) {}
    [[nodiscard]] static bool is_loopback_endpoint(std::string_view url) noexcept;
    [[nodiscard]] RuntimeStatus validate_config(const RuntimeConfig& config) const noexcept;
    [[nodiscard]] RuntimeResult discover_models(const RuntimeConfig& config) noexcept;
    [[nodiscard]] InferenceResponse run(const RuntimeConfig&, const InferenceRequest&,
        const std::vector<ModelInfo>&, const std::atomic_bool* cancellation_flag = nullptr) noexcept;
private:
    ILocalInferenceTransport& transport_;
};
[[nodiscard]] const char* to_string(RuntimeStatus status) noexcept;
} // namespace mtbx::hi::patch05
