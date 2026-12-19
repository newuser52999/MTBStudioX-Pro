#pragma once

#include "stage_generation_context.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <optional>
#include <shared_mutex>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace mtb::stage {

enum class ComputeBackend : std::uint8_t {
    CPU,
    DirectX12,
    Vulkan,
    OpenGL,
    HIP,
    NPU,
    Count
};

enum class ProviderExecution : std::uint8_t {
    Local,
    Online,
    Hybrid,
    Count
};

enum class ProviderSelectionMode : std::uint8_t {
    Automatic,
    Preferred,
    Required,
    Count
};

enum class ProviderAvailability : std::uint8_t {
    Available,
    Disabled,
    MissingDependency,
    UnsupportedHardware,
    InitialisationFailed,
    Count
};

[[nodiscard]] constexpr bool valid_backend(ComputeBackend backend) noexcept {
    return static_cast<std::uint8_t>(backend) <
           static_cast<std::uint8_t>(ComputeBackend::Count);
}

[[nodiscard]] constexpr std::string_view backend_name(
    ComputeBackend backend) noexcept
{
    using enum ComputeBackend;

    switch (backend) {
    case CPU:       return "CPU";
    case DirectX12: return "DirectX 12";
    case Vulkan:    return "Vulkan";
    case OpenGL:    return "OpenGL";
    case HIP:       return "AMD HIP";
    case NPU:       return "NPU";
    default:        return "Unknown";
    }
}

inline constexpr std::uint32_t known_layer_count =
    static_cast<std::uint32_t>(GenerationLayer::Lighting) + 1U;

static_assert(known_layer_count <= 32U);

[[nodiscard]] constexpr std::uint32_t layer_mask(
    GenerationLayer layer) noexcept
{
    const auto index = static_cast<std::uint32_t>(layer);
    return index < known_layer_count ? (std::uint32_t{1} << index) : 0U;
}

struct StageProviderCapabilities {
    std::uint32_t supported_layers = 0;

    std::uint64_t maximum_cells = 16'777'216ULL;
    std::uint64_t minimum_memory_bytes = 0;

    bool deterministic = false;
    bool supports_cancellation = false;
    bool supports_parallel_execution = false;
    bool supports_tiled_generation = false;

    [[nodiscard]] constexpr bool supports(GenerationLayer layer) const noexcept {
        return (supported_layers & layer_mask(layer)) != 0U;
    }

    [[nodiscard]] constexpr bool valid() const noexcept {
        constexpr std::uint32_t valid_mask =
            static_cast<std::uint32_t>((std::uint64_t{1} << known_layer_count) - 1U);

        return supported_layers != 0U &&
               (supported_layers & ~valid_mask) == 0U &&
               maximum_cells > 0U;
    }
};

struct StageProviderDescriptor {
    std::string id;
    std::string name;
    std::string version;

    ComputeBackend backend = ComputeBackend::CPU;
    ProviderExecution execution = ProviderExecution::Local;
    ProviderAvailability availability = ProviderAvailability::Disabled;

    StageProviderCapabilities capabilities{};

    std::int32_t priority = 0;

    bool enabled = true;
    bool requires_payment = false;

    [[nodiscard]] bool valid() const noexcept {
        return !id.empty() &&
               id.size() <= 256U &&
               !name.empty() &&
               name.size() <= 256U &&
               !version.empty() &&
               version.size() <= 64U &&
               valid_backend(backend) &&
               static_cast<std::uint8_t>(execution) <
                   static_cast<std::uint8_t>(ProviderExecution::Count) &&
               static_cast<std::uint8_t>(availability) <
                   static_cast<std::uint8_t>(ProviderAvailability::Count) &&
               capabilities.valid();
    }

    [[nodiscard]] bool available() const noexcept {
        return enabled && availability == ProviderAvailability::Available;
    }
};

struct StageProviderSelection {
    GenerationLayer layer = GenerationLayer::Terrain;
    ProviderSelectionMode mode = ProviderSelectionMode::Automatic;

    std::optional<std::string> preferred_provider;
    std::optional<ComputeBackend> preferred_backend;

    std::uint64_t required_cells = 1;
    std::optional<std::uint64_t> available_memory_bytes;

    bool local_only = true;
    bool allow_online = false;
    bool allow_paid = false;
    bool allow_cpu_fallback = true;

    bool require_deterministic = false;
    bool require_cancellation = true;
    bool require_tiled_generation = false;

    [[nodiscard]] bool valid() const noexcept {
        if (layer_mask(layer) == 0U ||
            required_cells == 0U ||
            static_cast<std::uint8_t>(mode) >=
                static_cast<std::uint8_t>(ProviderSelectionMode::Count)) {
            return false;
        }

        if (preferred_backend && !valid_backend(*preferred_backend)) {
            return false;
        }

        if (preferred_provider && preferred_provider->empty()) {
            return false;
        }

        if (local_only && allow_online) {
            return false;
        }

        if (mode == ProviderSelectionMode::Required &&
            !preferred_provider &&
            !preferred_backend) {
            return false;
        }

        return true;
    }
};

enum class ProviderSelectionStatus : std::uint8_t {
    Success,
    InvalidRequest,
    NoCompatibleProvider,
    RequiredProviderUnavailable
};

struct StageProviderSelectionResult {
    ProviderSelectionStatus status =
        ProviderSelectionStatus::NoCompatibleProvider;

    std::optional<StageProviderDescriptor> provider;

    bool used_cpu_fallback = false;
    bool used_alternative_provider = false;

    [[nodiscard]] bool success() const noexcept {
        return status == ProviderSelectionStatus::Success &&
               provider.has_value();
    }

    [[nodiscard]] explicit operator bool() const noexcept {
        return success();
    }
};

class StageProviderRegistry final {
public:
    static constexpr std::size_t maximum_providers = 1024U;

    StageProviderRegistry() = default;

    StageProviderRegistry(const StageProviderRegistry&) = delete;
    StageProviderRegistry& operator=(const StageProviderRegistry&) = delete;

    [[nodiscard]] bool register_provider(StageProviderDescriptor descriptor) {
        if (!descriptor.valid()) {
            return false;
        }

        std::unique_lock lock(mutex_);

        if (providers_.size() >= maximum_providers ||
            find_provider(descriptor.id) != providers_.end()) {
            return false;
        }

        providers_.push_back(std::move(descriptor));
        return true;
    }

    [[nodiscard]] bool unregister_provider(std::string_view id) {
        std::unique_lock lock(mutex_);

        const auto found = find_provider(id);
        if (found == providers_.end()) {
            return false;
        }

        providers_.erase(found);
        return true;
    }

    [[nodiscard]] bool set_enabled(std::string_view id, bool enabled) {
        std::unique_lock lock(mutex_);

        const auto found = find_provider(id);
        if (found == providers_.end()) {
            return false;
        }

        found->enabled = enabled;
        return true;
    }

    [[nodiscard]] bool set_availability(
        std::string_view id,
        ProviderAvailability availability)
    {
        if (static_cast<std::uint8_t>(availability) >=
            static_cast<std::uint8_t>(ProviderAvailability::Count)) {
            return false;
        }

        std::unique_lock lock(mutex_);

        const auto found = find_provider(id);
        if (found == providers_.end()) {
            return false;
        }

        found->availability = availability;
        return true;
    }

    [[nodiscard]] bool contains(std::string_view id) const {
        std::shared_lock lock(mutex_);
        return find_provider(id) != providers_.cend();
    }

    [[nodiscard]] std::optional<StageProviderDescriptor> get(
        std::string_view id) const
    {
        std::shared_lock lock(mutex_);

        const auto found = find_provider(id);
        if (found == providers_.cend()) {
            return std::nullopt;
        }

        return *found;
    }

    [[nodiscard]] std::vector<StageProviderDescriptor> snapshot() const {
        std::shared_lock lock(mutex_);
        return providers_;
    }

    [[nodiscard]] std::size_t size() const {
        std::shared_lock lock(mutex_);
        return providers_.size();
    }

    void clear() {
        std::unique_lock lock(mutex_);
        providers_.clear();
    }

    [[nodiscard]] StageProviderSelectionResult select(
        const StageProviderSelection& request) const
    {
        using enum ProviderSelectionStatus;

        if (!request.valid()) {
            return {
                InvalidRequest,
                std::nullopt,
                false,
                false
            };
        }

        std::shared_lock lock(mutex_);

        const StageProviderDescriptor* best = nullptr;

        for (const auto& provider : providers_) {
            if (!compatible(provider, request)) {
                continue;
            }

            if (request.mode == ProviderSelectionMode::Required &&
                !matches_preferences(provider, request)) {
                continue;
            }

            if (!best || better(provider, *best, request)) {
                best = &provider;
            }
        }

        if (!best) {
            return {
                request.mode == ProviderSelectionMode::Required
                    ? RequiredProviderUnavailable
                    : NoCompatibleProvider,
                std::nullopt,
                false,
                false
            };
        }

        const bool cpu_fallback =
            request.preferred_backend.has_value() &&
            *request.preferred_backend != ComputeBackend::CPU &&
            best->backend == ComputeBackend::CPU;

        const bool alternative = !matches_preferences(*best, request);

        return {
            Success,
            *best,
            cpu_fallback,
            alternative
        };
    }

private:
    using ProviderList = std::vector<StageProviderDescriptor>;

    [[nodiscard]] ProviderList::iterator find_provider(std::string_view id) {
        return std::ranges::find_if(
            providers_,
            [id](const auto& provider) {
                return provider.id == id;
            });
    }

    [[nodiscard]] ProviderList::const_iterator find_provider(
        std::string_view id) const
    {
        return std::ranges::find_if(
            providers_,
            [id](const auto& provider) {
                return provider.id == id;
            });
    }

    [[nodiscard]] static bool compatible(
        const StageProviderDescriptor& provider,
        const StageProviderSelection& request) noexcept
    {
        const auto& caps = provider.capabilities;

        if (!provider.available() ||
            !caps.supports(request.layer) ||
            caps.maximum_cells < request.required_cells) {
            return false;
        }

        if (request.available_memory_bytes &&
            caps.minimum_memory_bytes > *request.available_memory_bytes) {
            return false;
        }

        if (request.require_deterministic && !caps.deterministic) {
            return false;
        }

        if (request.require_cancellation && !caps.supports_cancellation) {
            return false;
        }

        if (request.require_tiled_generation &&
            !caps.supports_tiled_generation) {
            return false;
        }

        // Hybrid providers may use online services.
        // Treat them as non-local unless explicitly authorised.
        if (provider.execution != ProviderExecution::Local &&
            (request.local_only || !request.allow_online)) {
            return false;
        }

        if (provider.requires_payment && !request.allow_paid) {
            return false;
        }

        if (!request.allow_cpu_fallback &&
            request.preferred_backend &&
            *request.preferred_backend != ComputeBackend::CPU &&
            provider.backend == ComputeBackend::CPU) {
            return false;
        }

        return true;
    }

    [[nodiscard]] static bool matches_preferences(
        const StageProviderDescriptor& provider,
        const StageProviderSelection& request) noexcept
    {
        return (!request.preferred_provider ||
                provider.id == *request.preferred_provider) &&
               (!request.preferred_backend ||
                provider.backend == *request.preferred_backend);
    }

    [[nodiscard]] static bool better(
        const StageProviderDescriptor& candidate,
        const StageProviderDescriptor& current,
        const StageProviderSelection& request) noexcept
    {
        // Honour explicit preferred_provider first (online providers
        // are only reachable here when allow_online == true).
        if (request.preferred_provider) {
            const bool candidate_matches =
                candidate.id == *request.preferred_provider;
            const bool current_matches =
                current.id == *request.preferred_provider;

            if (candidate_matches != current_matches) {
                return candidate_matches;
            }
        }

        // Local-first selection.
        const bool candidate_local =
            candidate.execution == ProviderExecution::Local;
        const bool current_local =
            current.execution == ProviderExecution::Local;

        if (candidate_local != current_local) {
            return candidate_local;
        }

        if (request.preferred_backend) {
            const bool candidate_matches =
                candidate.backend == *request.preferred_backend;
            const bool current_matches =
                current.backend == *request.preferred_backend;

            if (candidate_matches != current_matches) {
                return candidate_matches;
            }
        }

        if (candidate.requires_payment != current.requires_payment) {
            return !candidate.requires_payment;
        }

        if (candidate.priority != current.priority) {
            return candidate.priority > current.priority;
        }

        // Stable selection independent of registration order.
        return candidate.id < current.id;
    }

    mutable std::shared_mutex mutex_;
    ProviderList providers_;
};

} // namespace mtb::stage
