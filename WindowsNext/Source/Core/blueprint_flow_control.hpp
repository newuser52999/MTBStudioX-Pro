#pragma once
// Shared Core Blueprint flow control: branches, conditions, loops and budgets.
// C++20, header-only, local-first.

#include "blueprint_execution_context.hpp"
#include "blueprint_node_registry.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace mtb::blueprint {

enum class ConditionOp : std::uint8_t {
    IsTruthy,
    IsFalsy,
    Equals,
    NotEquals,
    LessThan,
    LessOrEqual,
    GreaterThan,
    GreaterOrEqual,
    Contains,
    IsNull,
    IsNotNull
};

[[nodiscard]] constexpr std::string_view condition_op_name(
    const ConditionOp op) noexcept
{
    switch (op) {
    case ConditionOp::IsTruthy:
        return "IsTruthy";
    case ConditionOp::IsFalsy:
        return "IsFalsy";
    case ConditionOp::Equals:
        return "Equals";
    case ConditionOp::NotEquals:
        return "NotEquals";
    case ConditionOp::LessThan:
        return "LessThan";
    case ConditionOp::LessOrEqual:
        return "LessOrEqual";
    case ConditionOp::GreaterThan:
        return "GreaterThan";
    case ConditionOp::GreaterOrEqual:
        return "GreaterOrEqual";
    case ConditionOp::Contains:
        return "Contains";
    case ConditionOp::IsNull:
        return "IsNull";
    case ConditionOp::IsNotNull:
        return "IsNotNull";
    }
    return "Unknown";
}

enum class FlowDecisionStatus : std::uint8_t {
    Routed,
    Completed,
    LoopIterated,
    LoopFinished,
    LoopLimitExceeded,
    DepthLimitExceeded,
    TickBudgetExceeded,
    Cancelled,
    Blocked,
    InvalidSpec
};

[[nodiscard]] constexpr std::string_view flow_decision_status_name(
    const FlowDecisionStatus status) noexcept
{
    switch (status) {
    case FlowDecisionStatus::Routed:
        return "Routed";
    case FlowDecisionStatus::Completed:
        return "Completed";
    case FlowDecisionStatus::LoopIterated:
        return "LoopIterated";
    case FlowDecisionStatus::LoopFinished:
        return "LoopFinished";
    case FlowDecisionStatus::LoopLimitExceeded:
        return "LoopLimitExceeded";
    case FlowDecisionStatus::DepthLimitExceeded:
        return "DepthLimitExceeded";
    case FlowDecisionStatus::TickBudgetExceeded:
        return "TickBudgetExceeded";
    case FlowDecisionStatus::Cancelled:
        return "Cancelled";
    case FlowDecisionStatus::Blocked:
        return "Blocked";
    case FlowDecisionStatus::InvalidSpec:
        return "InvalidSpec";
    }
    return "Unknown";
}

enum class GateMode : std::uint8_t {
    Enter,
    Open,
    Close,
    Toggle
};

enum class LoopControlSignal : std::uint8_t {
    Continue,
    Break
};

struct FlowControlOptions {
    std::uint32_t max_execution_depth = 256U;
    std::uint32_t max_loop_iterations = 10'000U;
    std::uint64_t max_nodes_per_tick = 100'000U;
    std::size_t max_tracked_states = 8'192U;
    bool allow_loop_termination_on_limit = false;
};

struct BranchSpec {
    NodeId true_node = 0;
    NodeId false_node = 0;
    ConditionOp op = ConditionOp::IsTruthy;
    RuntimeValue rhs{};
    bool use_second_input_as_rhs = false;
};

struct SwitchCase {
    RuntimeValue match{};
    NodeId target_node = 0;
};

struct SwitchSpec {
    std::vector<SwitchCase> cases{};
    NodeId default_node = 0;
};

struct ForLoopSpec {
    std::int64_t first_index = 0;
    std::int64_t last_index = 0;
    std::int64_t step = 1;
    NodeId body_node = 0;
    NodeId completed_node = 0;
    std::uint32_t max_iterations_override = 0U;
};

struct WhileLoopSpec {
    ConditionOp op = ConditionOp::IsTruthy;
    RuntimeValue rhs{};
    NodeId body_node = 0;
    NodeId completed_node = 0;
    std::uint32_t max_iterations_override = 0U;
};

struct FlowRoutingDecision {
    bool allowed = true;
    FlowDecisionStatus status = FlowDecisionStatus::Routed;
    std::vector<NodeId> next_nodes{};
    std::vector<RuntimeValue> outputs{};
    std::string reason{};

    [[nodiscard]] NodeDispatchOutcome to_dispatch_outcome() const
    {
        if (!allowed) {
            return NodeDispatchOutcome::fail(
                reason.empty()
                    ? std::string(flow_decision_status_name(status))
                    : reason);
        }
        auto outcome = NodeDispatchOutcome::ok(outputs, next_nodes);
        outcome.explicit_routing = true;
        return outcome;
    }
};

struct FlowControlSnapshot {
    std::size_t active_for_loop_states = 0;
    std::size_t active_while_loop_states = 0;
    std::size_t active_gate_states = 0;
    std::size_t active_do_once_states = 0;
    std::size_t active_flip_flop_states = 0;
    std::uint64_t total_branches_evaluated = 0;
    std::uint64_t total_loop_iterations = 0;
    std::uint64_t total_loop_limit_hits = 0;
    std::uint64_t total_depth_limit_hits = 0;
    std::uint64_t total_budget_limit_hits = 0;
};

class BlueprintFlowController final {
public:
    explicit BlueprintFlowController(
        const FlowControlOptions& options = {}) noexcept
        : options_(sanitize_options(options))
    {
    }

    BlueprintFlowController(const BlueprintFlowController&) = delete;
    BlueprintFlowController& operator=(const BlueprintFlowController&) = delete;
    BlueprintFlowController(BlueprintFlowController&&) = delete;
    BlueprintFlowController& operator=(BlueprintFlowController&&) = delete;

    [[nodiscard]] static bool is_truthy(const RuntimeValue& val) noexcept
    {
        switch (val.kind()) {
        case RuntimeValueKind::Null:
            return false;
        case RuntimeValueKind::Bool:
            return val.as_bool().value_or(false);
        case RuntimeValueKind::Int64:
            return val.as_int64().value_or(0) != 0;
        case RuntimeValueKind::Uint64:
            return val.as_uint64().value_or(0U) != 0U;
        case RuntimeValueKind::Double: {
            const double d = val.as_double().value_or(0.0);
            return std::isfinite(d) && d != 0.0;
        }
        case RuntimeValueKind::String: {
            const auto sv = val.as_string();
            return sv.has_value() && !sv->empty();
        }
        case RuntimeValueKind::FloatArray: {
            const auto* arr = val.as_float_array();
            return arr != nullptr && !arr->empty();
        }
        case RuntimeValueKind::ByteBuffer: {
            const auto* buf = val.as_byte_buffer();
            return buf != nullptr && !buf->empty();
        }
        }
        return false;
    }

    [[nodiscard]] static bool evaluate_condition(
        const ConditionOp op,
        const RuntimeValue& lhs,
        const RuntimeValue& rhs = {}) noexcept
    {
        switch (op) {
        case ConditionOp::IsTruthy:
            return is_truthy(lhs);
        case ConditionOp::IsFalsy:
            return !is_truthy(lhs);
        case ConditionOp::IsNull:
            return lhs.is_null();
        case ConditionOp::IsNotNull:
            return !lhs.is_null();
        case ConditionOp::Contains: {
            const auto ls = lhs.as_string();
            const auto rs = rhs.as_string();
            if (ls.has_value() && rs.has_value()) {
                return ls->find(*rs) != std::string_view::npos;
            }
            return false;
        }
        case ConditionOp::Equals:
            return compare_values(lhs, rhs) == CompareRelation::Equal;
        case ConditionOp::NotEquals:
            return compare_values(lhs, rhs) != CompareRelation::Equal;
        case ConditionOp::LessThan:
            return compare_values(lhs, rhs) == CompareRelation::Less;
        case ConditionOp::LessOrEqual: {
            const auto rel = compare_values(lhs, rhs);
            return rel == CompareRelation::Less || rel == CompareRelation::Equal;
        }
        case ConditionOp::GreaterThan:
            return compare_values(lhs, rhs) == CompareRelation::Greater;
        case ConditionOp::GreaterOrEqual: {
            const auto rel = compare_values(lhs, rhs);
            return rel == CompareRelation::Greater ||
                rel == CompareRelation::Equal;
        }
        }
        return false;
    }

    [[nodiscard]] FlowRoutingDecision check_execution_budget(
        const BlueprintExecutionContext& context,
        const std::uint32_t depth,
        const std::uint64_t steps_in_tick)
    {
        if (context.is_cancelled()) {
            return FlowRoutingDecision{
                false,
                FlowDecisionStatus::Cancelled,
                {},
                {},
                "Execution cancelled"
            };
        }

        if (depth > options_.max_execution_depth) {
            std::scoped_lock lock(mutex_);
            total_depth_limit_hits_ =
                saturating_add(total_depth_limit_hits_, 1U);
            return FlowRoutingDecision{
                false,
                FlowDecisionStatus::DepthLimitExceeded,
                {},
                {},
                "Execution depth limit exceeded"
            };
        }

        // A zero context step limit means "unlimited" in
        // BlueprintExecutionContext::consume_step_budget. Preserve that
        // contract here and enforce only the flow controller's own cap.
        const std::uint64_t context_tick_cap =
            context.options().max_steps_per_tick;
        const std::uint64_t effective_tick_cap =
            context_tick_cap == 0U
                ? options_.max_nodes_per_tick
                : (std::min)(options_.max_nodes_per_tick, context_tick_cap);
        if (steps_in_tick >= effective_tick_cap) {
            std::scoped_lock lock(mutex_);
            total_budget_limit_hits_ =
                saturating_add(total_budget_limit_hits_, 1U);
            return FlowRoutingDecision{
                false,
                FlowDecisionStatus::TickBudgetExceeded,
                {},
                {},
                "Per-tick execution budget exceeded"
            };
        }

        return FlowRoutingDecision{
            true,
            FlowDecisionStatus::Routed,
            {},
            {},
            {}
        };
    }

    [[nodiscard]] FlowRoutingDecision evaluate_branch(
        const BranchSpec& spec,
        const RuntimeValue& lhs,
        const RuntimeValue& second_input = {})
    {
        const RuntimeValue& rhs =
            spec.use_second_input_as_rhs ? second_input : spec.rhs;
        const bool cond = evaluate_condition(spec.op, lhs, rhs);

        {
            std::scoped_lock lock(mutex_);
            total_branches_evaluated_ =
                saturating_add(total_branches_evaluated_, 1U);
        }

        FlowRoutingDecision decision;
        decision.allowed = true;
        decision.status = FlowDecisionStatus::Routed;
        decision.outputs.emplace_back(cond);
        const NodeId target = cond ? spec.true_node : spec.false_node;
        if (target != 0U) {
            decision.next_nodes.push_back(target);
        }
        return decision;
    }

    [[nodiscard]] FlowRoutingDecision evaluate_switch(
        const SwitchSpec& spec,
        const RuntimeValue& selector)
    {
        {
            std::scoped_lock lock(mutex_);
            total_branches_evaluated_ =
                saturating_add(total_branches_evaluated_, 1U);
        }

        FlowRoutingDecision decision;
        decision.allowed = true;
        decision.status = FlowDecisionStatus::Routed;
        decision.outputs.push_back(selector);

        NodeId chosen = spec.default_node;
        for (const auto& entry : spec.cases) {
            if (evaluate_condition(ConditionOp::Equals, selector, entry.match)) {
                chosen = entry.target_node;
                break;
            }
        }
        if (chosen != 0U) {
            decision.next_nodes.push_back(chosen);
        }
        return decision;
    }

    [[nodiscard]] FlowRoutingDecision evaluate_sequence(
        const std::span<const NodeId> targets) const
    {
        FlowRoutingDecision decision;
        decision.allowed = true;
        decision.status = FlowDecisionStatus::Routed;
        decision.next_nodes.reserve(targets.size());
        for (const NodeId id : targets) {
            if (id != 0U) {
                decision.next_nodes.push_back(id);
            }
        }
        return decision;
    }

    [[nodiscard]] FlowRoutingDecision step_for_loop(
        const GraphId graph_id,
        const NodeId node_id,
        const ForLoopSpec& spec,
        const LoopControlSignal signal = LoopControlSignal::Continue)
    {
        if (graph_id == 0U || node_id == 0U || spec.step == 0) {
            return FlowRoutingDecision{
                false,
                FlowDecisionStatus::InvalidSpec,
                {},
                {},
                "Invalid ForLoop specification"
            };
        }

        const std::uint32_t max_iters =
            effective_loop_limit(spec.max_iterations_override);
        const NodeKey key{graph_id, node_id};

        std::scoped_lock lock(mutex_);
        auto it = for_loops_.find(key);
        if (it == for_loops_.end()) {
            if (for_loops_.size() >= options_.max_tracked_states) {
                return FlowRoutingDecision{
                    false,
                    FlowDecisionStatus::Blocked,
                    {},
                    {},
                    "Flow controller tracked state capacity exceeded"
                };
            }
            ForLoopState init;
            init.next_index = spec.first_index;
            init.iterations = 0U;
            init.exhausted = false;
            it = for_loops_.emplace(key, init).first;
        }

        ForLoopState& state = it->second;
        const bool forward = spec.step > 0;
        const bool in_range = !state.exhausted &&
            (forward ? (state.next_index <= spec.last_index)
                     : (state.next_index >= spec.last_index));

        if (signal == LoopControlSignal::Break || !in_range) {
            const std::uint64_t completed_iters = state.iterations;
            for_loops_.erase(it);
            FlowRoutingDecision done;
            done.allowed = true;
            done.status = FlowDecisionStatus::LoopFinished;
            done.outputs.emplace_back(completed_iters);
            if (spec.completed_node != 0U) {
                done.next_nodes.push_back(spec.completed_node);
            }
            return done;
        }

        if (state.iterations >= max_iters) {
            const std::uint64_t completed_iters = state.iterations;
            for_loops_.erase(it);
            total_loop_limit_hits_ =
                saturating_add(total_loop_limit_hits_, 1U);
            FlowRoutingDecision hit;
            hit.status = FlowDecisionStatus::LoopLimitExceeded;
            hit.outputs.emplace_back(completed_iters);
            hit.reason = "ForLoop iteration limit exceeded";
            if (options_.allow_loop_termination_on_limit) {
                hit.allowed = true;
                if (spec.completed_node != 0U) {
                    hit.next_nodes.push_back(spec.completed_node);
                }
            } else {
                hit.allowed = false;
            }
            return hit;
        }

        const std::int64_t current_index = state.next_index;
        ++state.iterations;
        total_loop_iterations_ = saturating_add(total_loop_iterations_, 1U);

        if (forward) {
            if (current_index >
                (std::numeric_limits<std::int64_t>::max)() - spec.step)
            {
                state.exhausted = true;
            } else {
                state.next_index = current_index + spec.step;
            }
        } else {
            if (current_index <
                (std::numeric_limits<std::int64_t>::min)() - spec.step)
            {
                state.exhausted = true;
            } else {
                state.next_index = current_index + spec.step;
            }
        }

        FlowRoutingDecision step_res;
        step_res.allowed = true;
        step_res.status = FlowDecisionStatus::LoopIterated;
        step_res.outputs.emplace_back(current_index);
        step_res.outputs.emplace_back(
            static_cast<std::uint64_t>(state.iterations));
        if (spec.body_node != 0U) {
            step_res.next_nodes.push_back(spec.body_node);
        }
        return step_res;
    }

    [[nodiscard]] FlowRoutingDecision step_while_loop(
        const GraphId graph_id,
        const NodeId node_id,
        const WhileLoopSpec& spec,
        const RuntimeValue& condition_value,
        const LoopControlSignal signal = LoopControlSignal::Continue)
    {
        if (graph_id == 0U || node_id == 0U) {
            return FlowRoutingDecision{
                false,
                FlowDecisionStatus::InvalidSpec,
                {},
                {},
                "Invalid WhileLoop graph or node ID"
            };
        }

        const std::uint32_t max_iters =
            effective_loop_limit(spec.max_iterations_override);
        const NodeKey key{graph_id, node_id};

        std::scoped_lock lock(mutex_);
        auto it = while_loops_.find(key);
        if (it == while_loops_.end()) {
            if (while_loops_.size() >= options_.max_tracked_states) {
                return FlowRoutingDecision{
                    false,
                    FlowDecisionStatus::Blocked,
                    {},
                    {},
                    "Flow controller tracked state capacity exceeded"
                };
            }
            it = while_loops_.emplace(key, WhileLoopState{}).first;
        }

        const bool cond_met = signal != LoopControlSignal::Break &&
            evaluate_condition(spec.op, condition_value, spec.rhs);

        if (!cond_met) {
            const std::uint64_t total_iters = it->second.iterations;
            while_loops_.erase(it);
            FlowRoutingDecision done;
            done.allowed = true;
            done.status = FlowDecisionStatus::LoopFinished;
            done.outputs.emplace_back(total_iters);
            if (spec.completed_node != 0U) {
                done.next_nodes.push_back(spec.completed_node);
            }
            return done;
        }

        if (it->second.iterations >= max_iters) {
            const std::uint64_t total_iters = it->second.iterations;
            while_loops_.erase(it);
            total_loop_limit_hits_ =
                saturating_add(total_loop_limit_hits_, 1U);
            FlowRoutingDecision hit;
            hit.status = FlowDecisionStatus::LoopLimitExceeded;
            hit.outputs.emplace_back(total_iters);
            hit.reason = "WhileLoop iteration limit exceeded";
            if (options_.allow_loop_termination_on_limit) {
                hit.allowed = true;
                if (spec.completed_node != 0U) {
                    hit.next_nodes.push_back(spec.completed_node);
                }
            } else {
                hit.allowed = false;
            }
            return hit;
        }

        ++it->second.iterations;
        total_loop_iterations_ = saturating_add(total_loop_iterations_, 1U);

        FlowRoutingDecision step_res;
        step_res.allowed = true;
        step_res.status = FlowDecisionStatus::LoopIterated;
        step_res.outputs.emplace_back(
            static_cast<std::uint64_t>(it->second.iterations));
        if (spec.body_node != 0U) {
            step_res.next_nodes.push_back(spec.body_node);
        }
        return step_res;
    }

    [[nodiscard]] FlowRoutingDecision step_gate(
        const GraphId graph_id,
        const NodeId node_id,
        const GateMode mode,
        const NodeId exit_node,
        const bool initially_open = false)
    {
        if (graph_id == 0U || node_id == 0U) {
            return FlowRoutingDecision{
                false,
                FlowDecisionStatus::InvalidSpec,
                {},
                {},
                "Invalid Gate graph or node ID"
            };
        }

        const NodeKey key{graph_id, node_id};
        std::scoped_lock lock(mutex_);
        auto it = gates_.find(key);
        if (it == gates_.end()) {
            if (gates_.size() >= options_.max_tracked_states) {
                return FlowRoutingDecision{
                    false,
                    FlowDecisionStatus::Blocked,
                    {},
                    {},
                    "Gate state capacity exceeded"
                };
            }
            it = gates_.emplace(key, initially_open).first;
        }

        switch (mode) {
        case GateMode::Open:
            it->second = true;
            return FlowRoutingDecision{
                true, FlowDecisionStatus::Completed, {}, {RuntimeValue(true)}, {}};
        case GateMode::Close:
            it->second = false;
            return FlowRoutingDecision{
                true, FlowDecisionStatus::Completed, {}, {RuntimeValue(false)}, {}};
        case GateMode::Toggle:
            it->second = !it->second;
            return FlowRoutingDecision{
                true,
                FlowDecisionStatus::Completed,
                {},
                {RuntimeValue(it->second)},
                {}};
        case GateMode::Enter: {
            FlowRoutingDecision out;
            out.allowed = true;
            out.outputs.emplace_back(it->second);
            if (it->second && exit_node != 0U) {
                out.status = FlowDecisionStatus::Routed;
                out.next_nodes.push_back(exit_node);
            } else {
                out.status = FlowDecisionStatus::Completed;
            }
            return out;
        }
        }
        return FlowRoutingDecision{
            false, FlowDecisionStatus::InvalidSpec, {}, {}, "Unknown GateMode"};
    }

    [[nodiscard]] FlowRoutingDecision step_do_once(
        const GraphId graph_id,
        const NodeId node_id,
        const NodeId exit_node,
        const bool reset = false,
        const bool start_closed = false)
    {
        if (graph_id == 0U || node_id == 0U) {
            return FlowRoutingDecision{
                false,
                FlowDecisionStatus::InvalidSpec,
                {},
                {},
                "Invalid DoOnce graph or node ID"
            };
        }

        const NodeKey key{graph_id, node_id};
        std::scoped_lock lock(mutex_);
        auto it = do_once_fired_.find(key);
        if (it == do_once_fired_.end()) {
            if (do_once_fired_.size() >= options_.max_tracked_states) {
                return FlowRoutingDecision{
                    false,
                    FlowDecisionStatus::Blocked,
                    {},
                    {},
                    "DoOnce state capacity exceeded"
                };
            }
            it = do_once_fired_.emplace(key, start_closed).first;
        }

        if (reset) {
            it->second = false;
            return FlowRoutingDecision{
                true,
                FlowDecisionStatus::Completed,
                {},
                {RuntimeValue(false)},
                {}};
        }

        FlowRoutingDecision decision;
        decision.allowed = true;
        if (!it->second) {
            it->second = true;
            decision.status = FlowDecisionStatus::Routed;
            decision.outputs.emplace_back(true);
            if (exit_node != 0U) {
                decision.next_nodes.push_back(exit_node);
            }
        } else {
            decision.status = FlowDecisionStatus::Completed;
            decision.outputs.emplace_back(false);
        }
        return decision;
    }

    [[nodiscard]] FlowRoutingDecision step_flip_flop(
        const GraphId graph_id,
        const NodeId node_id,
        const NodeId node_a,
        const NodeId node_b)
    {
        if (graph_id == 0U || node_id == 0U) {
            return FlowRoutingDecision{
                false,
                FlowDecisionStatus::InvalidSpec,
                {},
                {},
                "Invalid FlipFlop graph or node ID"
            };
        }

        const NodeKey key{graph_id, node_id};
        std::scoped_lock lock(mutex_);
        auto it = flip_flops_.find(key);
        if (it == flip_flops_.end()) {
            if (flip_flops_.size() >= options_.max_tracked_states) {
                return FlowRoutingDecision{
                    false,
                    FlowDecisionStatus::Blocked,
                    {},
                    {},
                    "FlipFlop state capacity exceeded"
                };
            }
            it = flip_flops_.emplace(key, true).first;
        }

        const bool is_a = it->second;
        it->second = !it->second;

        FlowRoutingDecision decision;
        decision.allowed = true;
        decision.status = FlowDecisionStatus::Routed;
        decision.outputs.emplace_back(is_a);
        const NodeId target = is_a ? node_a : node_b;
        if (target != 0U) {
            decision.next_nodes.push_back(target);
        }
        return decision;
    }

    void reset_node_state(const GraphId graph_id, const NodeId node_id)
    {
        if (graph_id == 0U || node_id == 0U) {
            return;
        }
        const NodeKey key{graph_id, node_id};
        std::scoped_lock lock(mutex_);
        for_loops_.erase(key);
        while_loops_.erase(key);
        gates_.erase(key);
        do_once_fired_.erase(key);
        flip_flops_.erase(key);
    }

    void clear_graph(const GraphId graph_id)
    {
        if (graph_id == 0U) {
            return;
        }
        std::scoped_lock lock(mutex_);
        erase_graph_keys(for_loops_, graph_id);
        erase_graph_keys(while_loops_, graph_id);
        erase_graph_keys(gates_, graph_id);
        erase_graph_keys(do_once_fired_, graph_id);
        erase_graph_keys(flip_flops_, graph_id);
    }

    void reset()
    {
        std::scoped_lock lock(mutex_);
        for_loops_.clear();
        while_loops_.clear();
        gates_.clear();
        do_once_fired_.clear();
        flip_flops_.clear();
        total_branches_evaluated_ = 0U;
        total_loop_iterations_ = 0U;
        total_loop_limit_hits_ = 0U;
        total_depth_limit_hits_ = 0U;
        total_budget_limit_hits_ = 0U;
    }

    [[nodiscard]] FlowControlSnapshot snapshot() const
    {
        std::scoped_lock lock(mutex_);
        return FlowControlSnapshot{
            for_loops_.size(),
            while_loops_.size(),
            gates_.size(),
            do_once_fired_.size(),
            flip_flops_.size(),
            total_branches_evaluated_,
            total_loop_iterations_,
            total_loop_limit_hits_,
            total_depth_limit_hits_,
            total_budget_limit_hits_
        };
    }

    [[nodiscard]] FlowControlOptions options() const noexcept
    {
        return options_;
    }

private:
    enum class CompareRelation : std::uint8_t {
        Less,
        Equal,
        Greater,
        Unordered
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

    struct ForLoopState {
        std::int64_t next_index = 0;
        std::uint32_t iterations = 0;
        bool exhausted = false;
    };

    struct WhileLoopState {
        std::uint32_t iterations = 0;
    };

    [[nodiscard]] static FlowControlOptions sanitize_options(
        FlowControlOptions opts) noexcept
    {
        if (opts.max_execution_depth == 0U) {
            opts.max_execution_depth = 1U;
        }
        if (opts.max_loop_iterations == 0U) {
            opts.max_loop_iterations = 1U;
        }
        if (opts.max_nodes_per_tick == 0U) {
            opts.max_nodes_per_tick = 1U;
        }
        if (opts.max_tracked_states == 0U) {
            opts.max_tracked_states = 1U;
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

    template <typename MapType>
    static void erase_graph_keys(MapType& map, const GraphId graph_id)
    {
        for (auto it = map.begin(); it != map.end();) {
            if (it->first.graph_id == graph_id) {
                it = map.erase(it);
            } else {
                ++it;
            }
        }
    }

    [[nodiscard]] std::uint32_t effective_loop_limit(
        const std::uint32_t override_limit) const noexcept
    {
        if (override_limit == 0U) {
            return options_.max_loop_iterations;
        }
        return (std::min)(override_limit, options_.max_loop_iterations);
    }

    [[nodiscard]] static CompareRelation compare_values(
        const RuntimeValue& lhs,
        const RuntimeValue& rhs) noexcept
    {
        const auto lk = lhs.kind();
        const auto rk = rhs.kind();

        if (lk == RuntimeValueKind::Null && rk == RuntimeValueKind::Null) {
            return CompareRelation::Equal;
        }
        if (lk == RuntimeValueKind::Null || rk == RuntimeValueKind::Null) {
            return CompareRelation::Unordered;
        }

        if (lk == RuntimeValueKind::String && rk == RuntimeValueKind::String) {
            const auto ls = lhs.as_string();
            const auto rs = rhs.as_string();
            if (!ls.has_value() || !rs.has_value()) {
                return CompareRelation::Unordered;
            }
            if (*ls < *rs) {
                return CompareRelation::Less;
            }
            if (*ls > *rs) {
                return CompareRelation::Greater;
            }
            return CompareRelation::Equal;
        }

        if (lk == RuntimeValueKind::Bool && rk == RuntimeValueKind::Bool) {
            const bool lb = lhs.as_bool().value_or(false);
            const bool rb = rhs.as_bool().value_or(false);
            if (lb == rb) {
                return CompareRelation::Equal;
            }
            return lb ? CompareRelation::Greater : CompareRelation::Less;
        }

        const bool l_int = (lk == RuntimeValueKind::Int64 ||
                            lk == RuntimeValueKind::Uint64 ||
                            lk == RuntimeValueKind::Bool);
        const bool r_int = (rk == RuntimeValueKind::Int64 ||
                            rk == RuntimeValueKind::Uint64 ||
                            rk == RuntimeValueKind::Bool);
        if (l_int && r_int) {
            const auto li = lhs.as_int64();
            const auto ri = rhs.as_int64();
            if (li.has_value() && ri.has_value()) {
                if (*li < *ri) {
                    return CompareRelation::Less;
                }
                if (*li > *ri) {
                    return CompareRelation::Greater;
                }
                return CompareRelation::Equal;
            }
            const auto lu = lhs.as_uint64();
            const auto ru = rhs.as_uint64();
            if (lu.has_value() && ru.has_value()) {
                if (*lu < *ru) {
                    return CompareRelation::Less;
                }
                if (*lu > *ru) {
                    return CompareRelation::Greater;
                }
                return CompareRelation::Equal;
            }
            if (li.has_value() && *li < 0 && ru.has_value()) {
                return CompareRelation::Less;
            }
            if (lu.has_value() && ri.has_value() && *ri < 0) {
                return CompareRelation::Greater;
            }
        }

        const auto ld = lhs.as_double();
        const auto rd = rhs.as_double();
        if (ld.has_value() && rd.has_value()) {
            if (!std::isfinite(*ld) || !std::isfinite(*rd)) {
                return CompareRelation::Unordered;
            }
            if (*ld < *rd) {
                return CompareRelation::Less;
            }
            if (*ld > *rd) {
                return CompareRelation::Greater;
            }
            return CompareRelation::Equal;
        }

        if (lk == RuntimeValueKind::FloatArray &&
            rk == RuntimeValueKind::FloatArray)
        {
            const auto* la = lhs.as_float_array();
            const auto* ra = rhs.as_float_array();
            if (la != nullptr && ra != nullptr && *la == *ra) {
                return CompareRelation::Equal;
            }
            return CompareRelation::Unordered;
        }

        if (lk == RuntimeValueKind::ByteBuffer &&
            rk == RuntimeValueKind::ByteBuffer)
        {
            const auto* lb = lhs.as_byte_buffer();
            const auto* rb = rhs.as_byte_buffer();
            if (lb != nullptr && rb != nullptr && *lb == *rb) {
                return CompareRelation::Equal;
            }
            return CompareRelation::Unordered;
        }

        return CompareRelation::Unordered;
    }

    mutable std::mutex mutex_;
    FlowControlOptions options_{};
    std::unordered_map<NodeKey, ForLoopState, NodeKeyHash> for_loops_{};
    std::unordered_map<NodeKey, WhileLoopState, NodeKeyHash> while_loops_{};
    std::unordered_map<NodeKey, bool, NodeKeyHash> gates_{};
    std::unordered_map<NodeKey, bool, NodeKeyHash> do_once_fired_{};
    std::unordered_map<NodeKey, bool, NodeKeyHash> flip_flops_{};
    std::uint64_t total_branches_evaluated_ = 0U;
    std::uint64_t total_loop_iterations_ = 0U;
    std::uint64_t total_loop_limit_hits_ = 0U;
    std::uint64_t total_depth_limit_hits_ = 0U;
    std::uint64_t total_budget_limit_hits_ = 0U;
};

[[nodiscard]] inline bool register_standard_flow_nodes(
    BlueprintNodeRegistry& registry,
    BlueprintFlowController& controller)
{
    auto branch_ok = registry.register_or_replace(
        NodeDescriptor{
            "core.branch",
            "Branch",
            StudioDomain::Core,
            NodeKind::Branch,
            {
                {"condition", RuntimeValueKind::Null, true},
                {"true_node", RuntimeValueKind::Uint64, true},
                {"false_node", RuntimeValueKind::Uint64, true}
            },
            {{"taken", RuntimeValueKind::Bool, true}},
            true,
            4U
        },
        [&controller](const NodeInvocation& inv) -> NodeDispatchOutcome {
            if (inv.inputs.size() < 3U) {
                return NodeDispatchOutcome::fail("core.branch requires 3 inputs");
            }
            const auto t = inv.inputs[1].as_uint64();
            const auto f = inv.inputs[2].as_uint64();
            if (!t.has_value() || !f.has_value()) {
                return NodeDispatchOutcome::fail("core.branch targets must be uint64");
            }
            BranchSpec spec;
            spec.true_node = *t;
            spec.false_node = *f;
            return controller.evaluate_branch(spec, inv.inputs[0])
                .to_dispatch_outcome();
        });

    auto seq_ok = registry.register_or_replace(
        NodeDescriptor{
            "core.sequence",
            "Sequence",
            StudioDomain::Core,
            NodeKind::Branch,
            {},
            {},
            true,
            4U
        },
        [&controller](const NodeInvocation& inv) -> NodeDispatchOutcome {
            std::vector<NodeId> targets;
            targets.reserve(inv.inputs.size());
            for (const auto& v : inv.inputs) {
                if (const auto id = v.as_uint64()) {
                    targets.push_back(*id);
                }
            }
            return controller.evaluate_sequence(targets).to_dispatch_outcome();
        });

    auto do_once_ok = registry.register_or_replace(
        NodeDescriptor{
            "core.do_once",
            "DoOnce",
            StudioDomain::Core,
            NodeKind::Branch,
            {{"exit_node", RuntimeValueKind::Uint64, true}},
            {{"fired", RuntimeValueKind::Bool, true}},
            true,
            4U
        },
        [&controller](const NodeInvocation& inv) -> NodeDispatchOutcome {
            if (inv.inputs.empty()) {
                return NodeDispatchOutcome::fail("core.do_once requires exit_node");
            }
            const auto exit_id = inv.inputs[0].as_uint64();
            if (!exit_id.has_value()) {
                return NodeDispatchOutcome::fail("core.do_once exit_node must be uint64");
            }
            const bool reset = inv.inputs.size() > 1U &&
                BlueprintFlowController::is_truthy(inv.inputs[1]);
            return controller.step_do_once(
                inv.graph_id, inv.node_id, *exit_id, reset).to_dispatch_outcome();
        });

    auto flip_ok = registry.register_or_replace(
        NodeDescriptor{
            "core.flip_flop",
            "FlipFlop",
            StudioDomain::Core,
            NodeKind::Branch,
            {
                {"node_a", RuntimeValueKind::Uint64, true},
                {"node_b", RuntimeValueKind::Uint64, true}
            },
            {{"is_a", RuntimeValueKind::Bool, true}},
            true,
            4U
        },
        [&controller](const NodeInvocation& inv) -> NodeDispatchOutcome {
            if (inv.inputs.size() < 2U) {
                return NodeDispatchOutcome::fail("core.flip_flop requires 2 targets");
            }
            const auto a = inv.inputs[0].as_uint64();
            const auto b = inv.inputs[1].as_uint64();
            if (!a.has_value() || !b.has_value()) {
                return NodeDispatchOutcome::fail("core.flip_flop targets must be uint64");
            }
            return controller.step_flip_flop(
                inv.graph_id, inv.node_id, *a, *b).to_dispatch_outcome();
        });

    auto loop_ok = registry.register_or_replace(
        NodeDescriptor{
            "core.for_loop",
            "ForLoop",
            StudioDomain::Core,
            NodeKind::Loop,
            {
                {"first_index", RuntimeValueKind::Int64, true},
                {"last_index", RuntimeValueKind::Int64, true},
                {"step", RuntimeValueKind::Int64, true},
                {"body_node", RuntimeValueKind::Uint64, true},
                {"completed_node", RuntimeValueKind::Uint64, true}
            },
            {
                {"index", RuntimeValueKind::Int64, true},
                {"iteration", RuntimeValueKind::Uint64, true}
            },
            true,
            4U
        },
        [&controller](const NodeInvocation& inv) -> NodeDispatchOutcome {
            if (inv.inputs.size() < 5U) {
                return NodeDispatchOutcome::fail("core.for_loop requires 5 inputs");
            }
            const auto first = inv.inputs[0].as_int64();
            const auto last = inv.inputs[1].as_int64();
            const auto step = inv.inputs[2].as_int64();
            const auto body = inv.inputs[3].as_uint64();
            const auto done = inv.inputs[4].as_uint64();
            if (!first.has_value() || !last.has_value() || !step.has_value() ||
                !body.has_value() || !done.has_value())
            {
                return NodeDispatchOutcome::fail("core.for_loop invalid input types");
            }
            const LoopControlSignal sig =
                (inv.inputs.size() > 5U &&
                 BlueprintFlowController::is_truthy(inv.inputs[5]))
                ? LoopControlSignal::Break
                : LoopControlSignal::Continue;
            ForLoopSpec spec{*first, *last, *step, *body, *done, 0U};
            return controller.step_for_loop(
                inv.graph_id, inv.node_id, spec, sig).to_dispatch_outcome();
        });

    // Variadic inputs: selector, default target, then (case, target) pairs.
    auto switch_ok = registry.register_or_replace(
        NodeDescriptor{
            "core.switch", "Switch", StudioDomain::Core,
            NodeKind::Branch, {}, {}, true, 4U
        },
        [&controller](const NodeInvocation& inv) -> NodeDispatchOutcome {
            if (inv.inputs.size() < 2U || inv.inputs.size() % 2U != 0U) {
                return NodeDispatchOutcome::fail("core.switch requires selector, default and case/target pairs");
            }
            const auto fallback = inv.inputs[1].as_uint64();
            if (!fallback || *fallback == 0U) {
                return NodeDispatchOutcome::fail("core.switch requires a nonzero default target");
            }
            SwitchSpec spec;
            spec.default_node = *fallback;
            for (std::size_t i = 2U; i < inv.inputs.size(); i += 2U) {
                const auto target = inv.inputs[i + 1U].as_uint64();
                if (!target || *target == 0U) {
                    return NodeDispatchOutcome::fail("core.switch invalid case target");
                }
                spec.cases.push_back({inv.inputs[i], *target});
            }
            return controller.evaluate_switch(spec, inv.inputs[0])
                .to_dispatch_outcome();
        });

    auto while_ok = registry.register_or_replace(
        NodeDescriptor{
            "core.while_loop", "WhileLoop", StudioDomain::Core,
            NodeKind::Loop,
            {{"condition", RuntimeValueKind::Null, true},
             {"body_node", RuntimeValueKind::Uint64, true},
             {"completed_node", RuntimeValueKind::Uint64, true},
             {"break", RuntimeValueKind::Bool, false}},
            {{"iteration", RuntimeValueKind::Uint64, true}}, true, 4U
        },
        [&controller](const NodeInvocation& inv) -> NodeDispatchOutcome {
            if (inv.inputs.size() < 3U || inv.inputs.size() > 4U) {
                return NodeDispatchOutcome::fail("core.while_loop invalid input count");
            }
            const auto body = inv.inputs[1].as_uint64();
            const auto done = inv.inputs[2].as_uint64();
            if (!body || !done || *body == 0U || *done == 0U) {
                return NodeDispatchOutcome::fail("core.while_loop invalid targets");
            }
            WhileLoopSpec spec;
            spec.body_node = *body;
            spec.completed_node = *done;
            const auto signal = inv.inputs.size() == 4U &&
                BlueprintFlowController::is_truthy(inv.inputs[3])
                ? LoopControlSignal::Break : LoopControlSignal::Continue;
            return controller.step_while_loop(inv.graph_id, inv.node_id,
                spec, inv.inputs[0], signal).to_dispatch_outcome();
        });

    auto gate_ok = registry.register_or_replace(
        NodeDescriptor{
            "core.gate", "Gate", StudioDomain::Core,
            NodeKind::Branch,
            {{"mode", RuntimeValueKind::Uint64, true},
             {"exit_node", RuntimeValueKind::Uint64, true},
             {"initially_open", RuntimeValueKind::Bool, false}},
            {{"open", RuntimeValueKind::Bool, true}}, true, 4U
        },
        [&controller](const NodeInvocation& inv) -> NodeDispatchOutcome {
            if (inv.inputs.size() < 2U || inv.inputs.size() > 3U) {
                return NodeDispatchOutcome::fail("core.gate invalid input count");
            }
            const auto mode = inv.inputs[0].as_uint64();
            const auto target = inv.inputs[1].as_uint64();
            if (!mode || *mode > static_cast<std::uint64_t>(GateMode::Toggle) ||
                !target || *target == 0U) {
                return NodeDispatchOutcome::fail("core.gate invalid mode or target");
            }
            const bool initially_open = inv.inputs.size() == 3U &&
                BlueprintFlowController::is_truthy(inv.inputs[2]);
            return controller.step_gate(inv.graph_id, inv.node_id,
                static_cast<GateMode>(*mode), *target, initially_open)
                .to_dispatch_outcome();
        });

    return gate_ok == NodeRegistryError::None &&
        while_ok == NodeRegistryError::None &&
        switch_ok == NodeRegistryError::None &&
        branch_ok == NodeRegistryError::None &&
        seq_ok == NodeRegistryError::None &&
        do_once_ok == NodeRegistryError::None &&
        flip_ok == NodeRegistryError::None &&
        loop_ok == NodeRegistryError::None;
}

} // namespace mtb::blueprint