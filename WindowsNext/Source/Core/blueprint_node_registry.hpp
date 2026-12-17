#pragma once

// Shared Core Blueprint node registration and bounded callback dispatch.
// C++20, header-only, local-first.

#include "blueprint_execution_context.hpp"

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <functional>
#include <limits>
#include <memory>
#include <mutex>
#include <optional>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace mtb::blueprint {

enum class StudioDomain : std::uint8_t {
    Core,
    Game,
    Video,
    Animation,
    Audio,
    Simulation,
    Hybrid
};

[[nodiscard]] constexpr std::string_view studio_domain_name(
    const StudioDomain domain) noexcept
{
    switch (domain) {
    case StudioDomain::Core:
        return "Core";
    case StudioDomain::Game:
        return "Game";
    case StudioDomain::Video:
        return "Video";
    case StudioDomain::Animation:
        return "Animation";
    case StudioDomain::Audio:
        return "Audio";
    case StudioDomain::Simulation:
        return "Simulation";
    case StudioDomain::Hybrid:
        return "Hybrid";
    }
    return "Unknown";
}

enum class NodeKind : std::uint8_t {
    Action,
    Condition,
    Pure,
    Branch,
    Loop,
    Event,
    Subgraph
};

[[nodiscard]] constexpr std::string_view node_kind_name(
    const NodeKind kind) noexcept
{
    switch (kind) {
    case NodeKind::Action:
        return "Action";
    case NodeKind::Condition:
        return "Condition";
    case NodeKind::Pure:
        return "Pure";
    case NodeKind::Branch:
        return "Branch";
    case NodeKind::Loop:
        return "Loop";
    case NodeKind::Event:
        return "Event";
    case NodeKind::Subgraph:
        return "Subgraph";
    }
    return "Unknown";
}

enum class NodeRegistryError : std::uint8_t {
    None,
    InvalidArgument,
    AlreadyRegistered,
    NotFound,
    CapacityExceeded,
    InvalidCallback,
    Disabled,
    ExecutionFailed,
    ExceptionThrown
};

[[nodiscard]] constexpr std::string_view node_registry_error_name(
    const NodeRegistryError err) noexcept
{
    switch (err) {
    case NodeRegistryError::None:
        return "None";
    case NodeRegistryError::InvalidArgument:
        return "InvalidArgument";
    case NodeRegistryError::AlreadyRegistered:
        return "AlreadyRegistered";
    case NodeRegistryError::NotFound:
        return "NotFound";
    case NodeRegistryError::CapacityExceeded:
        return "CapacityExceeded";
    case NodeRegistryError::InvalidCallback:
        return "InvalidCallback";
    case NodeRegistryError::Disabled:
        return "Disabled";
    case NodeRegistryError::ExecutionFailed:
        return "ExecutionFailed";
    case NodeRegistryError::ExceptionThrown:
        return "ExceptionThrown";
    }
    return "Unknown";
}

struct NodePinDescriptor {
    std::string name{};
    RuntimeValueKind value_kind = RuntimeValueKind::Null;
    bool required = false;
};

struct NodeDescriptor {
    std::string type_id{};
    std::string display_name{};
    StudioDomain domain = StudioDomain::Core;
    NodeKind kind = NodeKind::Action;
    std::vector<NodePinDescriptor> inputs{};
    std::vector<NodePinDescriptor> outputs{};
    bool enabled = true;
    std::uint32_t max_outputs = 64U;
};

struct NodeInvocation {
    GraphId graph_id = 0;
    NodeId node_id = 0;
    std::string_view type_id{};
    BlueprintExecutionContext& context;
    std::span<const RuntimeValue> inputs{};
};

struct NodeDispatchOutcome {
    bool succeeded = true;
    std::vector<RuntimeValue> outputs{};
    std::vector<NodeId> next_nodes{};
    std::string error_message{};
    bool explicit_routing = false;

    [[nodiscard]] static NodeDispatchOutcome ok(
        std::vector<RuntimeValue> out = {},
        std::vector<NodeId> next = {})
    {
        NodeDispatchOutcome res;
        res.succeeded = true;
        res.outputs = std::move(out);
        res.next_nodes = std::move(next);
        return res;
    }

    [[nodiscard]] static NodeDispatchOutcome fail(std::string message)
    {
        NodeDispatchOutcome res;
        res.succeeded = false;
        res.error_message = std::move(message);
        return res;
    }
};

using NodeCallback = std::function<NodeDispatchOutcome(const NodeInvocation&)>;

struct NodeDispatchResult {
    NodeRegistryError error = NodeRegistryError::None;
    NodeDispatchOutcome outcome{};

    [[nodiscard]] explicit operator bool() const noexcept
    {
        return error == NodeRegistryError::None && outcome.succeeded;
    }
};

struct NodeRegistryOptions {
    std::size_t max_registered_types = 2048U;
    std::size_t max_type_id_bytes = 128U;
    std::size_t max_pins_per_node = 64U;
    std::size_t max_error_message_bytes = 512U;
    bool allow_replace = false;
};

struct NodeTypeSummary {
    std::string type_id{};
    std::string display_name{};
    StudioDomain domain = StudioDomain::Core;
    NodeKind kind = NodeKind::Action;
    std::size_t input_count = 0;
    std::size_t output_count = 0;
    bool enabled = true;
    std::uint64_t dispatch_count = 0;
    std::uint64_t failure_count = 0;
};

class BlueprintNodeRegistry final {
public:
    explicit BlueprintNodeRegistry(
        const NodeRegistryOptions& options = {}) noexcept
        : options_(sanitize_options(options))
    {
    }

    BlueprintNodeRegistry(const BlueprintNodeRegistry&) = delete;
    BlueprintNodeRegistry& operator=(const BlueprintNodeRegistry&) = delete;
    BlueprintNodeRegistry(BlueprintNodeRegistry&&) = delete;
    BlueprintNodeRegistry& operator=(BlueprintNodeRegistry&&) = delete;

    [[nodiscard]] NodeRegistryOptions options() const
    {
        std::scoped_lock lock(mutex_);
        return options_;
    }

    NodeRegistryError register_node(
        NodeDescriptor descriptor,
        NodeCallback callback)
    {
        if (!callback) {
            return NodeRegistryError::InvalidCallback;
        }
        if (descriptor.type_id.empty() ||
            descriptor.type_id.size() > options_.max_type_id_bytes ||
            descriptor.inputs.size() > options_.max_pins_per_node ||
            descriptor.outputs.size() > options_.max_pins_per_node ||
            !valid_pins(descriptor.inputs) ||
            !valid_pins(descriptor.outputs))
        {
            return NodeRegistryError::InvalidArgument;
        }

        if (descriptor.display_name.empty()) {
            descriptor.display_name = descriptor.type_id;
        }

        auto entry = std::make_shared<RegisteredNode>();
        entry->descriptor = std::move(descriptor);
        entry->callback = std::move(callback);
        entry->enabled.store(
            entry->descriptor.enabled,
            std::memory_order_relaxed);

        std::scoped_lock lock(mutex_);
        const auto it = entries_.find(entry->descriptor.type_id);
        if (it != entries_.end()) {
            if (!options_.allow_replace) {
                return NodeRegistryError::AlreadyRegistered;
            }
            it->second = std::move(entry);
            return NodeRegistryError::None;
        }

        if (entries_.size() >= options_.max_registered_types) {
            return NodeRegistryError::CapacityExceeded;
        }

        std::string key = entry->descriptor.type_id;
        entries_.emplace(std::move(key), std::move(entry));
        return NodeRegistryError::None;
    }

    NodeRegistryError register_or_replace(
        NodeDescriptor descriptor,
        NodeCallback callback)
    {
        if (!callback) {
            return NodeRegistryError::InvalidCallback;
        }
        if (descriptor.type_id.empty() ||
            descriptor.type_id.size() > options_.max_type_id_bytes ||
            descriptor.inputs.size() > options_.max_pins_per_node ||
            descriptor.outputs.size() > options_.max_pins_per_node ||
            !valid_pins(descriptor.inputs) ||
            !valid_pins(descriptor.outputs))
        {
            return NodeRegistryError::InvalidArgument;
        }

        if (descriptor.display_name.empty()) {
            descriptor.display_name = descriptor.type_id;
        }

        auto entry = std::make_shared<RegisteredNode>();
        entry->descriptor = std::move(descriptor);
        entry->callback = std::move(callback);
        entry->enabled.store(
            entry->descriptor.enabled,
            std::memory_order_relaxed);

        std::scoped_lock lock(mutex_);
        const auto it = entries_.find(entry->descriptor.type_id);
        if (it != entries_.end()) {
            it->second = std::move(entry);
            return NodeRegistryError::None;
        }
        if (entries_.size() >= options_.max_registered_types) {
            return NodeRegistryError::CapacityExceeded;
        }
        std::string key = entry->descriptor.type_id;
        entries_.emplace(std::move(key), std::move(entry));
        return NodeRegistryError::None;
    }

    bool unregister_node(const std::string_view type_id)
    {
        if (type_id.empty()) {
            return false;
        }
        std::scoped_lock lock(mutex_);
        const auto it = entries_.find(type_id);
        if (it == entries_.end()) {
            return false;
        }
        entries_.erase(it);
        return true;
    }

    bool set_enabled(
        const std::string_view type_id,
        const bool enabled)
    {
        if (type_id.empty()) {
            return false;
        }
        std::scoped_lock lock(mutex_);
        const auto it = entries_.find(type_id);
        if (it == entries_.end()) {
            return false;
        }
        it->second->enabled.store(enabled, std::memory_order_relaxed);
        return true;
    }

    [[nodiscard]] bool contains(const std::string_view type_id) const
    {
        if (type_id.empty()) {
            return false;
        }
        std::scoped_lock lock(mutex_);
        return entries_.contains(type_id);
    }

    [[nodiscard]] std::optional<NodeDescriptor> find(
        const std::string_view type_id) const
    {
        if (type_id.empty()) {
            return std::nullopt;
        }
        std::scoped_lock lock(mutex_);
        const auto it = entries_.find(type_id);
        if (it == entries_.end()) {
            return std::nullopt;
        }
        NodeDescriptor copy = it->second->descriptor;
        copy.enabled = it->second->enabled.load(std::memory_order_relaxed);
        return copy;
    }

    [[nodiscard]] std::optional<NodeTypeSummary> summary(
        const std::string_view type_id) const
    {
        if (type_id.empty()) {
            return std::nullopt;
        }
        std::scoped_lock lock(mutex_);
        const auto it = entries_.find(type_id);
        if (it == entries_.end()) {
            return std::nullopt;
        }
        return make_summary(*it->second);
    }

    [[nodiscard]] std::vector<NodeTypeSummary> list_nodes(
        const std::optional<StudioDomain> domain = std::nullopt) const
    {
        std::vector<NodeTypeSummary> result;
        {
            std::scoped_lock lock(mutex_);
            result.reserve(entries_.size());
            for (const auto& [key, entry] : entries_) {
                (void)key;
                if (!domain.has_value() || entry->descriptor.domain == *domain) {
                    result.push_back(make_summary(*entry));
                }
            }
        }
        std::ranges::sort(
            result,
            [](const NodeTypeSummary& a, const NodeTypeSummary& b) {
                return a.type_id < b.type_id;
            });
        return result;
    }

    [[nodiscard]] std::size_t size() const
    {
        std::scoped_lock lock(mutex_);
        return entries_.size();
    }

    void clear()
    {
        std::scoped_lock lock(mutex_);
        entries_.clear();
    }

    [[nodiscard]] NodeDispatchResult dispatch(
        const std::string_view type_id,
        const GraphId graph_id,
        const NodeId node_id,
        BlueprintExecutionContext& context,
        const std::span<const RuntimeValue> inputs = {}) const
    {
        NodeDispatchResult result;
        if (type_id.empty() || graph_id == 0U || node_id == 0U) {
            result.error = NodeRegistryError::InvalidArgument;
            result.outcome.succeeded = false;
            return result;
        }

        std::shared_ptr<RegisteredNode> entry;
        {
            std::scoped_lock lock(mutex_);
            const auto it = entries_.find(type_id);
            if (it == entries_.end()) {
                result.error = NodeRegistryError::NotFound;
                result.outcome.succeeded = false;
                return result;
            }
            entry = it->second;
        }

        if (!entry->enabled.load(std::memory_order_relaxed)) {
            result.error = NodeRegistryError::Disabled;
            result.outcome.succeeded = false;
            return result;
        }

        if (!validate_required_inputs(entry->descriptor.inputs, inputs)) {
            result.error = NodeRegistryError::InvalidArgument;
            result.outcome.succeeded = false;
            result.outcome.error_message = "Input pin validation failed";
            return result;
        }

        entry->dispatch_count.fetch_add(1U, std::memory_order_relaxed);

        try {
            const NodeInvocation invocation{
                graph_id,
                node_id,
                entry->descriptor.type_id,
                context,
                inputs
            };
            result.outcome = entry->callback(invocation);
            if (result.outcome.outputs.size() > entry->descriptor.max_outputs) {
                result.outcome.outputs.resize(entry->descriptor.max_outputs);
            }
            if (result.outcome.error_message.size() >
                options_.max_error_message_bytes)
            {
                result.outcome.error_message.resize(
                    options_.max_error_message_bytes);
            }
            if (!result.outcome.succeeded) {
                entry->failure_count.fetch_add(1U, std::memory_order_relaxed);
                result.error = NodeRegistryError::ExecutionFailed;
            } else {
                result.error = NodeRegistryError::None;
            }
        } catch (const std::exception& ex) {
            entry->failure_count.fetch_add(1U, std::memory_order_relaxed);
            result.error = NodeRegistryError::ExceptionThrown;
            result.outcome.succeeded = false;
            result.outcome.outputs.clear();
            result.outcome.next_nodes.clear();
            result.outcome.error_message = truncate_msg(ex.what());
        } catch (...) {
            entry->failure_count.fetch_add(1U, std::memory_order_relaxed);
            result.error = NodeRegistryError::ExceptionThrown;
            result.outcome.succeeded = false;
            result.outcome.outputs.clear();
            result.outcome.next_nodes.clear();
            result.outcome.error_message = "Unknown node callback exception";
        }
        return result;
    }

private:
    struct RegisteredNode {
        NodeDescriptor descriptor{};
        NodeCallback callback{};
        std::atomic<bool> enabled{true};
        std::atomic<std::uint64_t> dispatch_count{0U};
        std::atomic<std::uint64_t> failure_count{0U};
    };

    struct TransparentStringHash {
        using is_transparent = void;

        [[nodiscard]] std::size_t operator()(
            const std::string_view sv) const noexcept
        {
            return std::hash<std::string_view>{}(sv);
        }

        [[nodiscard]] std::size_t operator()(
            const std::string& s) const noexcept
        {
            return std::hash<std::string_view>{}(s);
        }
    };

    [[nodiscard]] static NodeRegistryOptions sanitize_options(
        NodeRegistryOptions opts) noexcept
    {
        if (opts.max_type_id_bytes == 0U) {
            opts.max_type_id_bytes = 128U;
        }
        if (opts.max_pins_per_node == 0U) {
            opts.max_pins_per_node = 64U;
        }
        if (opts.max_error_message_bytes == 0U) {
            opts.max_error_message_bytes = 512U;
        }
        return opts;
    }

    [[nodiscard]] static bool valid_pins(
        const std::vector<NodePinDescriptor>& pins) noexcept
    {
        for (const auto& pin : pins) {
            if (pin.name.empty()) {
                return false;
            }
        }
        return true;
    }

    [[nodiscard]] static bool validate_required_inputs(
        const std::vector<NodePinDescriptor>& pin_defs,
        const std::span<const RuntimeValue> inputs) noexcept
    {
        for (std::size_t i = 0; i < pin_defs.size(); ++i) {
            const auto& def = pin_defs[i];
            if (i >= inputs.size()) {
                if (def.required) {
                    return false;
                }
                continue;
            }
            if (def.value_kind != RuntimeValueKind::Null &&
                inputs[i].kind() != def.value_kind)
            {
                if (def.required || !inputs[i].is_null()) {
                    return false;
                }
            }
        }
        return true;
    }

    [[nodiscard]] static NodeTypeSummary make_summary(
        const RegisteredNode& entry)
    {
        return NodeTypeSummary{
            entry.descriptor.type_id,
            entry.descriptor.display_name,
            entry.descriptor.domain,
            entry.descriptor.kind,
            entry.descriptor.inputs.size(),
            entry.descriptor.outputs.size(),
            entry.enabled.load(std::memory_order_relaxed),
            entry.dispatch_count.load(std::memory_order_relaxed),
            entry.failure_count.load(std::memory_order_relaxed)
        };
    }

    [[nodiscard]] std::string truncate_msg(const char* msg) const
    {
        if (msg == nullptr) {
            return {};
        }
        const std::string_view sv(msg);
        if (sv.size() <= options_.max_error_message_bytes) {
            return std::string(sv);
        }
        return std::string(sv.substr(0U, options_.max_error_message_bytes));
    }

    mutable std::mutex mutex_;
    NodeRegistryOptions options_{};
    std::unordered_map<
        std::string,
        std::shared_ptr<RegisteredNode>,
        TransparentStringHash,
        std::equal_to<>> entries_;
};

} // namespace mtb::blueprint