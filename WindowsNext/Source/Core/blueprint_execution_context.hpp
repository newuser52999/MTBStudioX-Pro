#pragma once

// Shared Core Blueprint runtime execution state and bounded graph variables.
// C++20, header-only, local-first.

#include "blueprint_debugger.hpp"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <unordered_map>
#include <utility>
#include <variant>
#include <vector>

namespace mtb::blueprint {

enum class RuntimeValueKind : std::uint8_t {
    Null,
    Bool,
    Int64,
    Uint64,
    Double,
    String,
    FloatArray,
    ByteBuffer
};

[[nodiscard]] constexpr std::string_view runtime_value_kind_name(
    const RuntimeValueKind kind) noexcept
{
    switch (kind) {
    case RuntimeValueKind::Null:
        return "Null";
    case RuntimeValueKind::Bool:
        return "Bool";
    case RuntimeValueKind::Int64:
        return "Int64";
    case RuntimeValueKind::Uint64:
        return "Uint64";
    case RuntimeValueKind::Double:
        return "Double";
    case RuntimeValueKind::String:
        return "String";
    case RuntimeValueKind::FloatArray:
        return "FloatArray";
    case RuntimeValueKind::ByteBuffer:
        return "ByteBuffer";
    }
    return "Unknown";
}

class RuntimeValue final {
public:
    using Variant = std::variant<
        std::monostate,
        bool,
        std::int64_t,
        std::uint64_t,
        double,
        std::string,
        std::vector<double>,
        std::vector<std::uint8_t>>;

    RuntimeValue() noexcept = default;

    RuntimeValue(const bool v) noexcept
        : data_(v)
    {
    }

    RuntimeValue(const std::int32_t v) noexcept
        : data_(static_cast<std::int64_t>(v))
    {
    }

    RuntimeValue(const std::int64_t v) noexcept
        : data_(v)
    {
    }

    RuntimeValue(const std::uint32_t v) noexcept
        : data_(static_cast<std::uint64_t>(v))
    {
    }

    RuntimeValue(const std::uint64_t v) noexcept
        : data_(v)
    {
    }

    RuntimeValue(const double v) noexcept
        : data_(v)
    {
    }

    RuntimeValue(const char* v)
        : data_(v != nullptr ? std::string(v) : std::string())
    {
    }

    RuntimeValue(const std::string_view v)
        : data_(std::string(v))
    {
    }

    RuntimeValue(std::string v) noexcept
        : data_(std::move(v))
    {
    }

    RuntimeValue(std::vector<double> v) noexcept
        : data_(std::move(v))
    {
    }

    RuntimeValue(std::vector<std::uint8_t> v) noexcept
        : data_(std::move(v))
    {
    }

    [[nodiscard]] RuntimeValueKind kind() const noexcept
    {
        switch (data_.index()) {
        case 0U:
            return RuntimeValueKind::Null;
        case 1U:
            return RuntimeValueKind::Bool;
        case 2U:
            return RuntimeValueKind::Int64;
        case 3U:
            return RuntimeValueKind::Uint64;
        case 4U:
            return RuntimeValueKind::Double;
        case 5U:
            return RuntimeValueKind::String;
        case 6U:
            return RuntimeValueKind::FloatArray;
        case 7U:
            return RuntimeValueKind::ByteBuffer;
        default:
            return RuntimeValueKind::Null;
        }
    }

    [[nodiscard]] bool is_null() const noexcept
    {
        return std::holds_alternative<std::monostate>(data_);
    }

    [[nodiscard]] std::optional<bool> as_bool() const noexcept
    {
        if (const auto* p = std::get_if<bool>(&data_)) {
            return *p;
        }
        if (const auto* p = std::get_if<std::int64_t>(&data_)) {
            return *p != 0;
        }
        if (const auto* p = std::get_if<std::uint64_t>(&data_)) {
            return *p != 0U;
        }
        return std::nullopt;
    }

    [[nodiscard]] std::optional<std::int64_t> as_int64() const noexcept
    {
        if (const auto* p = std::get_if<std::int64_t>(&data_)) {
            return *p;
        }
        if (const auto* p = std::get_if<std::uint64_t>(&data_)) {
            if (*p <= static_cast<std::uint64_t>(
                          (std::numeric_limits<std::int64_t>::max)()))
            {
                return static_cast<std::int64_t>(*p);
            }
            return std::nullopt;
        }
        if (const auto* p = std::get_if<bool>(&data_)) {
            return *p ? 1 : 0;
        }
        return std::nullopt;
    }

    [[nodiscard]] std::optional<std::uint64_t> as_uint64() const noexcept
    {
        if (const auto* p = std::get_if<std::uint64_t>(&data_)) {
            return *p;
        }
        if (const auto* p = std::get_if<std::int64_t>(&data_)) {
            if (*p >= 0) {
                return static_cast<std::uint64_t>(*p);
            }
            return std::nullopt;
        }
        if (const auto* p = std::get_if<bool>(&data_)) {
            return *p ? 1U : 0U;
        }
        return std::nullopt;
    }

    [[nodiscard]] std::optional<double> as_double() const noexcept
    {
        if (const auto* p = std::get_if<double>(&data_)) {
            return *p;
        }
        if (const auto* p = std::get_if<std::int64_t>(&data_)) {
            return static_cast<double>(*p);
        }
        if (const auto* p = std::get_if<std::uint64_t>(&data_)) {
            return static_cast<double>(*p);
        }
        if (const auto* p = std::get_if<bool>(&data_)) {
            return *p ? 1.0 : 0.0;
        }
        return std::nullopt;
    }

    [[nodiscard]] std::optional<std::string_view> as_string() const noexcept
    {
        if (const auto* p = std::get_if<std::string>(&data_)) {
            return std::string_view(*p);
        }
        return std::nullopt;
    }

    [[nodiscard]] const std::vector<double>* as_float_array() const noexcept
    {
        return std::get_if<std::vector<double>>(&data_);
    }

    [[nodiscard]] const std::vector<std::uint8_t>* as_byte_buffer() const noexcept
    {
        return std::get_if<std::vector<std::uint8_t>>(&data_);
    }

    [[nodiscard]] const Variant& raw() const noexcept
    {
        return data_;
    }

    [[nodiscard]] std::size_t payload_bytes() const noexcept
    {
        switch (data_.index()) {
        case 5U:
            return std::get<std::string>(data_).size();
        case 6U:
            return std::get<std::vector<double>>(data_).size() *
                sizeof(double);
        case 7U:
            return std::get<std::vector<std::uint8_t>>(data_).size();
        default:
            return 0U;
        }
    }

    [[nodiscard]] std::size_t estimated_bytes() const noexcept
    {
        return sizeof(RuntimeValue) + payload_bytes();
    }

    bool operator==(const RuntimeValue&) const = default;

private:
    Variant data_{std::monostate{}};
};

enum class VariableScope : std::uint8_t {
    Global,
    Graph,
    Node,
    FrameTransient
};

[[nodiscard]] constexpr std::string_view variable_scope_name(
    const VariableScope scope) noexcept
{
    switch (scope) {
    case VariableScope::Global:
        return "Global";
    case VariableScope::Graph:
        return "Graph";
    case VariableScope::Node:
        return "Node";
    case VariableScope::FrameTransient:
        return "FrameTransient";
    }
    return "Unknown";
}

enum class RuntimeNodeStatus : std::uint8_t {
    Pending,
    Ready,
    Running,
    Completed,
    Failed,
    Skipped,
    Cancelled
};

[[nodiscard]] constexpr std::string_view runtime_node_status_name(
    const RuntimeNodeStatus status) noexcept
{
    switch (status) {
    case RuntimeNodeStatus::Pending:
        return "Pending";
    case RuntimeNodeStatus::Ready:
        return "Ready";
    case RuntimeNodeStatus::Running:
        return "Running";
    case RuntimeNodeStatus::Completed:
        return "Completed";
    case RuntimeNodeStatus::Failed:
        return "Failed";
    case RuntimeNodeStatus::Skipped:
        return "Skipped";
    case RuntimeNodeStatus::Cancelled:
        return "Cancelled";
    }
    return "Unknown";
}

enum class ContextError : std::uint8_t {
    None,
    InvalidArgument,
    VariableLimitExceeded,
    MemoryLimitExceeded,
    ValueTooLarge,
    InvalidNumber,
    NodeLimitExceeded,
    BudgetExhausted,
    TickLimitExceeded,
    Cancelled
};

[[nodiscard]] constexpr std::string_view context_error_name(
    const ContextError err) noexcept
{
    switch (err) {
    case ContextError::None:
        return "None";
    case ContextError::InvalidArgument:
        return "InvalidArgument";
    case ContextError::VariableLimitExceeded:
        return "VariableLimitExceeded";
    case ContextError::MemoryLimitExceeded:
        return "MemoryLimitExceeded";
    case ContextError::ValueTooLarge:
        return "ValueTooLarge";
    case ContextError::InvalidNumber:
        return "InvalidNumber";
    case ContextError::NodeLimitExceeded:
        return "NodeLimitExceeded";
    case ContextError::BudgetExhausted:
        return "BudgetExhausted";
    case ContextError::TickLimitExceeded:
        return "TickLimitExceeded";
    case ContextError::Cancelled:
        return "Cancelled";
    }
    return "Unknown";
}

struct ExecutionContextOptions {
    std::size_t max_variables = 4096U;
    std::size_t max_value_bytes = 256U * 1024U;
    std::size_t max_total_variable_bytes = 16U * 1024U * 1024U;
    std::size_t max_node_states = 8192U;
    std::size_t max_variable_name_bytes = 256U;
    std::size_t max_error_message_bytes = 512U;
    std::uint64_t max_steps_per_tick = 10000U;
    std::uint64_t max_ticks = 0U;
    bool allow_non_finite_doubles = false;
};

struct VariableEntry {
    VariableScope scope = VariableScope::Global;
    GraphId graph_id = 0;
    NodeId node_id = 0;
    std::string name{};
    RuntimeValue value{};
};

struct NodeRuntimeState {
    GraphId graph_id = 0;
    NodeId node_id = 0;
    RuntimeNodeStatus status = RuntimeNodeStatus::Pending;
    std::uint64_t execution_count = 0;
    ExecutionSequence last_sequence = 0;
    std::string last_error{};
};

struct ExecutionContextSnapshot {
    GraphId active_graph_id = 0;
    std::uint64_t tick_index = 0;
    std::uint64_t steps_in_tick = 0;
    std::uint64_t total_steps = 0;
    std::size_t variable_count = 0;
    std::size_t variable_bytes = 0;
    std::size_t node_state_count = 0;
    bool cancelled = false;
    bool tick_active = false;
};

class BlueprintExecutionContext final {
public:
    explicit BlueprintExecutionContext(
        const ExecutionContextOptions& options = {}) noexcept
        : options_(sanitize_options(options))
    {
    }

    BlueprintExecutionContext(const BlueprintExecutionContext&) = delete;
    BlueprintExecutionContext& operator=(
        const BlueprintExecutionContext&) = delete;
    BlueprintExecutionContext(BlueprintExecutionContext&&) = delete;
    BlueprintExecutionContext& operator=(BlueprintExecutionContext&&) = delete;

    [[nodiscard]] ExecutionContextOptions options() const
    {
        std::scoped_lock lock(mutex_);
        return options_;
    }

    void request_cancel() noexcept
    {
        cancelled_.store(true, std::memory_order_release);
    }

    void clear_cancel() noexcept
    {
        cancelled_.store(false, std::memory_order_release);
    }

    [[nodiscard]] bool is_cancelled() const noexcept
    {
        return cancelled_.load(std::memory_order_acquire);
    }

    ContextError begin_tick(const GraphId graph_id)
    {
        if (graph_id == 0U) {
            return ContextError::InvalidArgument;
        }
        if (is_cancelled()) {
            return ContextError::Cancelled;
        }
        std::scoped_lock lock(mutex_);
        if (options_.max_ticks != 0U && tick_index_ >= options_.max_ticks) {
            return ContextError::TickLimitExceeded;
        }
        clear_scope_locked(VariableScope::FrameTransient, graph_id);
        active_graph_id_ = graph_id;
        tick_active_ = true;
        steps_in_tick_ = 0U;
        tick_index_ = saturating_add(tick_index_, 1U);
        return ContextError::None;
    }

    void end_tick() noexcept
    {
        std::scoped_lock lock(mutex_);
        if (active_graph_id_ != 0U) {
            clear_scope_locked(
                VariableScope::FrameTransient,
                active_graph_id_);
        }
        tick_active_ = false;
    }

    ContextError consume_step_budget(const std::uint64_t steps = 1U)
    {
        if (is_cancelled()) {
            return ContextError::Cancelled;
        }
        if (steps == 0U) {
            return ContextError::None;
        }
        std::scoped_lock lock(mutex_);
        if (options_.max_steps_per_tick != 0U) {
            if (steps > options_.max_steps_per_tick ||
                steps_in_tick_ > options_.max_steps_per_tick - steps)
            {
                return ContextError::BudgetExhausted;
            }
        }
        steps_in_tick_ = saturating_add(steps_in_tick_, steps);
        total_steps_ = saturating_add(total_steps_, steps);
        return ContextError::None;
    }

    ContextError set_variable(
        const VariableScope scope,
        const GraphId graph_id,
        const NodeId node_id,
        const std::string_view name,
        RuntimeValue value)
    {
        if (!valid_scope_target(scope, graph_id, node_id) ||
            name.empty() ||
            name.size() > options_.max_variable_name_bytes)
        {
            return ContextError::InvalidArgument;
        }
        if (!validate_value_numbers(value)) {
            return ContextError::InvalidNumber;
        }
        if (value.payload_bytes() > options_.max_value_bytes) {
            return ContextError::ValueTooLarge;
        }

        const GraphId norm_graph =
            scope == VariableScope::Global ? 0U : graph_id;
        const NodeId norm_node =
            scope == VariableScope::Node ? node_id : 0U;

        std::scoped_lock lock(mutex_);
        const std::size_t new_entry_bytes =
            sizeof(VariableKey) + name.size() + value.estimated_bytes();

        const VariableKeyView lookup{scope, norm_graph, norm_node, name};
        if (const auto it = variables_.find(lookup); it != variables_.end()) {
            const std::size_t old_bytes = it->second.bytes;
            if (new_entry_bytes > old_bytes) {
                const std::size_t delta = new_entry_bytes - old_bytes;
                if (delta > options_.max_total_variable_bytes -
                        total_variable_bytes_)
                {
                    return ContextError::MemoryLimitExceeded;
                }
                total_variable_bytes_ += delta;
            } else {
                total_variable_bytes_ -= (old_bytes - new_entry_bytes);
            }
            it->second.value = std::move(value);
            it->second.bytes = new_entry_bytes;
            return ContextError::None;
        }

        if (variables_.size() >= options_.max_variables) {
            return ContextError::VariableLimitExceeded;
        }
        if (new_entry_bytes >
            options_.max_total_variable_bytes - total_variable_bytes_)
        {
            return ContextError::MemoryLimitExceeded;
        }

        VariableKey key{scope, norm_graph, norm_node, std::string(name)};
        variables_.emplace(
            std::move(key),
            VariableRecord{std::move(value), new_entry_bytes});
        total_variable_bytes_ += new_entry_bytes;
        return ContextError::None;
    }

    ContextError set_global_variable(
        const std::string_view name,
        RuntimeValue value)
    {
        return set_variable(
            VariableScope::Global,
            0U,
            0U,
            name,
            std::move(value));
    }

    ContextError set_graph_variable(
        const GraphId graph_id,
        const std::string_view name,
        RuntimeValue value)
    {
        return set_variable(
            VariableScope::Graph,
            graph_id,
            0U,
            name,
            std::move(value));
    }

    ContextError set_node_variable(
        const GraphId graph_id,
        const NodeId node_id,
        const std::string_view name,
        RuntimeValue value)
    {
        return set_variable(
            VariableScope::Node,
            graph_id,
            node_id,
            name,
            std::move(value));
    }

    ContextError set_transient_variable(
        const GraphId graph_id,
        const std::string_view name,
        RuntimeValue value)
    {
        return set_variable(
            VariableScope::FrameTransient,
            graph_id,
            0U,
            name,
            std::move(value));
    }

    [[nodiscard]] std::optional<RuntimeValue> get_variable(
        const VariableScope scope,
        const GraphId graph_id,
        const NodeId node_id,
        const std::string_view name) const
    {
        if (!valid_scope_target(scope, graph_id, node_id) || name.empty()) {
            return std::nullopt;
        }
        const GraphId norm_graph =
            scope == VariableScope::Global ? 0U : graph_id;
        const NodeId norm_node =
            scope == VariableScope::Node ? node_id : 0U;

        std::scoped_lock lock(mutex_);
        const auto it = variables_.find(
            VariableKeyView{scope, norm_graph, norm_node, name});
        if (it == variables_.end()) {
            return std::nullopt;
        }
        return it->second.value;
    }

    [[nodiscard]] std::optional<RuntimeValue> get_global_variable(
        const std::string_view name) const
    {
        return get_variable(VariableScope::Global, 0U, 0U, name);
    }

    [[nodiscard]] std::optional<RuntimeValue> get_graph_variable(
        const GraphId graph_id,
        const std::string_view name) const
    {
        return get_variable(VariableScope::Graph, graph_id, 0U, name);
    }

    [[nodiscard]] std::optional<RuntimeValue> get_node_variable(
        const GraphId graph_id,
        const NodeId node_id,
        const std::string_view name) const
    {
        return get_variable(VariableScope::Node, graph_id, node_id, name);
    }

    [[nodiscard]] std::optional<RuntimeValue> get_transient_variable(
        const GraphId graph_id,
        const std::string_view name) const
    {
        return get_variable(VariableScope::FrameTransient, graph_id, 0U, name);
    }

    [[nodiscard]] bool has_variable(
        const VariableScope scope,
        const GraphId graph_id,
        const NodeId node_id,
        const std::string_view name) const
    {
        if (!valid_scope_target(scope, graph_id, node_id) || name.empty()) {
            return false;
        }
        const GraphId norm_graph =
            scope == VariableScope::Global ? 0U : graph_id;
        const NodeId norm_node =
            scope == VariableScope::Node ? node_id : 0U;

        std::scoped_lock lock(mutex_);
        return variables_.contains(
            VariableKeyView{scope, norm_graph, norm_node, name});
    }

    bool remove_variable(
        const VariableScope scope,
        const GraphId graph_id,
        const NodeId node_id,
        const std::string_view name)
    {
        if (!valid_scope_target(scope, graph_id, node_id) || name.empty()) {
            return false;
        }
        const GraphId norm_graph =
            scope == VariableScope::Global ? 0U : graph_id;
        const NodeId norm_node =
            scope == VariableScope::Node ? node_id : 0U;

        std::scoped_lock lock(mutex_);
        const auto it = variables_.find(
            VariableKeyView{scope, norm_graph, norm_node, name});
        if (it == variables_.end()) {
            return false;
        }
        total_variable_bytes_ -= it->second.bytes;
        variables_.erase(it);
        return true;
    }

    void clear_variables(
        const VariableScope scope,
        const GraphId graph_id = 0U)
    {
        std::scoped_lock lock(mutex_);
        clear_scope_locked(scope, graph_id);
    }

    [[nodiscard]] std::vector<VariableEntry> list_variables(
        const VariableScope scope,
        const GraphId graph_id = 0U) const
    {
        std::scoped_lock lock(mutex_);
        std::vector<VariableEntry> result;
        for (const auto& [key, record] : variables_) {
            if (key.scope == scope &&
                (graph_id == 0U || key.graph_id == graph_id))
            {
                result.push_back(VariableEntry{
                    key.scope,
                    key.graph_id,
                    key.node_id,
                    key.name,
                    record.value
                });
            }
        }
        return result;
    }

    ContextError set_node_state(
        const GraphId graph_id,
        const NodeId node_id,
        const RuntimeNodeStatus status,
        const std::string_view error = {},
        const ExecutionSequence sequence = 0U)
    {
        if (graph_id == 0U || node_id == 0U) {
            return ContextError::InvalidArgument;
        }
        std::scoped_lock lock(mutex_);
        const NodeKey key{graph_id, node_id};
        auto it = node_states_.find(key);
        if (it == node_states_.end()) {
            if (node_states_.size() >= options_.max_node_states) {
                return ContextError::NodeLimitExceeded;
            }
            NodeRuntimeState state;
            state.graph_id = graph_id;
            state.node_id = node_id;
            state.status = status;
            if (status == RuntimeNodeStatus::Running) {
                state.execution_count = 1U;
            }
            state.last_sequence = sequence;
            state.last_error = truncate_error(error);
            node_states_.emplace(key, std::move(state));
            return ContextError::None;
        }

        NodeRuntimeState& state = it->second;
        state.status = status;
        if (status == RuntimeNodeStatus::Running) {
            state.execution_count = saturating_add(state.execution_count, 1U);
        }
        if (sequence != 0U) {
            state.last_sequence = sequence;
        }
        state.last_error = truncate_error(error);
        return ContextError::None;
    }

    [[nodiscard]] std::optional<NodeRuntimeState> node_state(
        const GraphId graph_id,
        const NodeId node_id) const
    {
        if (graph_id == 0U || node_id == 0U) {
            return std::nullopt;
        }
        std::scoped_lock lock(mutex_);
        const auto it = node_states_.find(NodeKey{graph_id, node_id});
        if (it == node_states_.end()) {
            return std::nullopt;
        }
        return it->second;
    }

    void clear_graph_state(const GraphId graph_id)
    {
        if (graph_id == 0U) {
            return;
        }
        std::scoped_lock lock(mutex_);
        for (auto it = variables_.begin(); it != variables_.end();) {
            if (it->first.scope != VariableScope::Global &&
                it->first.graph_id == graph_id)
            {
                total_variable_bytes_ -= it->second.bytes;
                it = variables_.erase(it);
            } else {
                ++it;
            }
        }
        for (auto it = node_states_.begin(); it != node_states_.end();) {
            if (it->first.graph_id == graph_id) {
                it = node_states_.erase(it);
            } else {
                ++it;
            }
        }
        if (active_graph_id_ == graph_id) {
            active_graph_id_ = 0U;
            tick_active_ = false;
            steps_in_tick_ = 0U;
        }
    }

    void reset()
    {
        cancelled_.store(false, std::memory_order_release);
        std::scoped_lock lock(mutex_);
        variables_.clear();
        node_states_.clear();
        total_variable_bytes_ = 0U;
        active_graph_id_ = 0U;
        tick_index_ = 0U;
        steps_in_tick_ = 0U;
        total_steps_ = 0U;
        tick_active_ = false;
    }

    [[nodiscard]] ExecutionContextSnapshot snapshot() const
    {
        std::scoped_lock lock(mutex_);
        return ExecutionContextSnapshot{
            active_graph_id_,
            tick_index_,
            steps_in_tick_,
            total_steps_,
            variables_.size(),
            total_variable_bytes_,
            node_states_.size(),
            is_cancelled(),
            tick_active_
        };
    }

private:
    struct VariableKey {
        VariableScope scope = VariableScope::Global;
        GraphId graph_id = 0;
        NodeId node_id = 0;
        std::string name{};
        bool operator==(const VariableKey&) const = default;
    };

    struct VariableKeyView {
        VariableScope scope = VariableScope::Global;
        GraphId graph_id = 0;
        NodeId node_id = 0;
        std::string_view name{};
    };

    struct VariableKeyHash {
        using is_transparent = void;

        [[nodiscard]] static std::size_t compute(
            const VariableScope scope,
            const GraphId graph_id,
            const NodeId node_id,
            const std::string_view name) noexcept
        {
            std::uint64_t h = 0x9E3779B97F4A7C15ULL ^
                static_cast<std::uint64_t>(scope);
            h = mix_u64(h ^ (graph_id * 0xBF58476D1CE4E5B9ULL));
            h = mix_u64(h ^ (node_id * 0x94D049BB133111EBULL));
            const std::uint64_t nh = static_cast<std::uint64_t>(
                std::hash<std::string_view>{}(name));
            h = mix_u64(h ^ nh);
            return static_cast<std::size_t>(h);
        }

        [[nodiscard]] std::size_t operator()(
            const VariableKey& key) const noexcept
        {
            return compute(key.scope, key.graph_id, key.node_id, key.name);
        }

        [[nodiscard]] std::size_t operator()(
            const VariableKeyView& key) const noexcept
        {
            return compute(key.scope, key.graph_id, key.node_id, key.name);
        }

    private:
        [[nodiscard]] static constexpr std::uint64_t mix_u64(
            std::uint64_t x) noexcept
        {
            x ^= (x >> 30U);
            x *= 0xBF58476D1CE4E5B9ULL;
            x ^= (x >> 27U);
            return x;
        }
    };

    struct VariableKeyEqual {
        using is_transparent = void;

        [[nodiscard]] bool operator()(
            const VariableKey& a,
            const VariableKey& b) const noexcept
        {
            return a.scope == b.scope &&
                a.graph_id == b.graph_id &&
                a.node_id == b.node_id &&
                a.name == b.name;
        }

        [[nodiscard]] bool operator()(
            const VariableKey& a,
            const VariableKeyView& b) const noexcept
        {
            return a.scope == b.scope &&
                a.graph_id == b.graph_id &&
                a.node_id == b.node_id &&
                a.name == b.name;
        }

        [[nodiscard]] bool operator()(
            const VariableKeyView& a,
            const VariableKey& b) const noexcept
        {
            return operator()(b, a);
        }
    };

    struct VariableRecord {
        RuntimeValue value{};
        std::size_t bytes = 0;
    };

    struct NodeKey {
        GraphId graph_id = 0;
        NodeId node_id = 0;
        bool operator==(const NodeKey&) const noexcept = default;
    };

    struct NodeKeyHash {
        [[nodiscard]] std::size_t operator()(
            const NodeKey& key) const noexcept
        {
            std::uint64_t h = key.graph_id * 0x9E3779B97F4A7C15ULL;
            h ^= (key.node_id * 0xBF58476D1CE4E5B9ULL) +
                0x9E3779B97F4A7C15ULL + (h << 6U) + (h >> 2U);
            h ^= (h >> 30U);
            h *= 0xBF58476D1CE4E5B9ULL;
            h ^= (h >> 27U);
            return static_cast<std::size_t>(h);
        }
    };

    [[nodiscard]] static ExecutionContextOptions sanitize_options(
        ExecutionContextOptions opts) noexcept
    {
        if (opts.max_variable_name_bytes == 0U) {
            opts.max_variable_name_bytes = 256U;
        }
        return opts;
    }

    [[nodiscard]] static constexpr std::uint64_t saturating_add(
        const std::uint64_t a,
        const std::uint64_t b) noexcept
    {
        const std::uint64_t max_val =
            (std::numeric_limits<std::uint64_t>::max)();
        return b > (max_val - a) ? max_val : a + b;
    }

    [[nodiscard]] static constexpr bool valid_scope_target(
        const VariableScope scope,
        const GraphId graph_id,
        const NodeId node_id) noexcept
    {
        switch (scope) {
        case VariableScope::Global:
            return true;
        case VariableScope::Graph:
        case VariableScope::FrameTransient:
            return graph_id != 0U;
        case VariableScope::Node:
            return graph_id != 0U && node_id != 0U;
        }
        return false;
    }

    [[nodiscard]] bool validate_value_numbers(
        const RuntimeValue& value) const noexcept
    {
        if (options_.allow_non_finite_doubles) {
            return true;
        }
        if (value.kind() == RuntimeValueKind::Double) {
            const auto d = value.as_double();
            return d.has_value() && std::isfinite(*d);
        }
        if (value.kind() == RuntimeValueKind::FloatArray) {
            const auto* vec = value.as_float_array();
            if (vec == nullptr) {
                return false;
            }
            for (const double x : *vec) {
                if (!std::isfinite(x)) {
                    return false;
                }
            }
        }
        return true;
    }

    [[nodiscard]] std::string truncate_error(
        const std::string_view error) const
    {
        if (error.size() <= options_.max_error_message_bytes) {
            return std::string(error);
        }
        return std::string(
            error.substr(0U, options_.max_error_message_bytes));
    }

    void clear_scope_locked(
        const VariableScope scope,
        const GraphId graph_id)
    {
        for (auto it = variables_.begin(); it != variables_.end();) {
            if (it->first.scope == scope &&
                (graph_id == 0U || it->first.graph_id == graph_id))
            {
                total_variable_bytes_ -= it->second.bytes;
                it = variables_.erase(it);
            } else {
                ++it;
            }
        }
    }

    mutable std::mutex mutex_;
    ExecutionContextOptions options_{};
    std::atomic<bool> cancelled_{false};
    std::unordered_map<
        VariableKey,
        VariableRecord,
        VariableKeyHash,
        VariableKeyEqual> variables_;
    std::unordered_map<NodeKey, NodeRuntimeState, NodeKeyHash> node_states_;
    std::size_t total_variable_bytes_ = 0U;
    GraphId active_graph_id_ = 0U;
    std::uint64_t tick_index_ = 0U;
    std::uint64_t steps_in_tick_ = 0U;
    std::uint64_t total_steps_ = 0U;
    bool tick_active_ = false;
};

} // namespace mtb::blueprint