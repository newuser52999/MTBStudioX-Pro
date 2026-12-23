// MTBSTUDIOX PRO | UNS-08A | Shared inference provider contract
// C++20 | Project V9 | CPU/native-first | ZERO CUDA
// Core-only contract: no GUI, AppShell, CMake, CI, network or model dependency.
#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace mtb::intelligence {
enum class OperatingMode : std::uint8_t { LocalNative = 0, LocalAi = 1, Hybrid = 2 };
enum class ProviderLocality : std::uint8_t { InProcess = 0, LocalService = 1, RemoteService = 2 };
enum class NetworkOperation : std::uint8_t { WebResearch = 0, GitHubAccess = 1, RemoteInference = 2, ModelDownload = 3 };
enum class ProviderError : std::uint8_t {
    None = 0, Disabled, ApprovalRequired, NetworkPermissionDenied,
    ProviderUnavailable, InvalidRequest, ResourceLimit, InferenceFailed
};

struct InternetPermissions final {
    bool internet_enabled{false};
    bool web_research{false};
    bool github_access{false};
    bool remote_inference{false};
    bool model_downloads{false};

    [[nodiscard]] constexpr bool permits(NetworkOperation operation) const noexcept {
        if (!internet_enabled) return false;
        switch (operation) {
            case NetworkOperation::WebResearch: return web_research;
            case NetworkOperation::GitHubAccess: return github_access;
            case NetworkOperation::RemoteInference: return remote_inference;
            case NetworkOperation::ModelDownload: return model_downloads;
        }
        return false;
    }
};

struct ProviderPolicy final {
    OperatingMode mode{OperatingMode::LocalNative};
    bool ai_enabled{false};
    InternetPermissions internet{};

    [[nodiscard]] constexpr ProviderError authorize(
        ProviderLocality locality, bool request_approved) const noexcept {
        if (mode == OperatingMode::LocalNative || !ai_enabled) return ProviderError::Disabled;
        if (locality != ProviderLocality::RemoteService) return ProviderError::None;
        if (!request_approved) return ProviderError::ApprovalRequired;
        if (!internet.permits(NetworkOperation::RemoteInference))
            return ProviderError::NetworkPermissionDenied;
        return ProviderError::None;
    }
    [[nodiscard]] constexpr bool native_algorithms_enabled() const noexcept { return true; }
    [[nodiscard]] constexpr bool ai_may_run() const noexcept {
        return ai_enabled && mode != OperatingMode::LocalNative;
    }
    [[nodiscard]] constexpr bool hybrid_combines_native_and_ai() const noexcept {
        return mode == OperatingMode::Hybrid && ai_may_run();
    }
};

inline constexpr std::size_t kMaxPromptBytes = 1u * 1024u * 1024u;
inline constexpr std::size_t kMaxResponseBytes = 8u * 1024u * 1024u;

struct InferenceRequest final {
    std::string prompt;
    std::string system_context;
    std::uint64_t request_id{0};
    std::uint64_t memory_budget_bytes{0};
    bool user_approved_remote_data{false};
};
struct InferenceResponse final {
    std::string text;
    std::string model_id;
    std::uint64_t prompt_tokens{0};
    std::uint64_t generated_tokens{0};
};
struct ProviderResult final {
    InferenceResponse response{};
    ProviderError error{ProviderError::None};
    [[nodiscard]] constexpr bool ok() const noexcept { return error == ProviderError::None; }
};

class IInferenceProvider {
public:
    virtual ~IInferenceProvider() = default;
    [[nodiscard]] virtual std::string_view id() const noexcept = 0;
    [[nodiscard]] virtual ProviderLocality locality() const noexcept = 0;
    [[nodiscard]] virtual bool available() const noexcept = 0;
    // Implementations must enforce policy before dispatch. This interface
    // itself performs no networking, model loading or downloads.
    [[nodiscard]] virtual ProviderResult infer(
        const InferenceRequest& request, const ProviderPolicy& policy) = 0;
};

[[nodiscard]] inline ProviderError validate_request(const InferenceRequest& request) noexcept {
    if (request.prompt.empty() || request.prompt.size() > kMaxPromptBytes ||
        request.system_context.size() > kMaxPromptBytes) return ProviderError::InvalidRequest;
    if (request.memory_budget_bytes == 0u) return ProviderError::ResourceLimit;
    return ProviderError::None;
}
}  // namespace mtb::intelligence
