#pragma once
// Shared Core Blueprint runtime executor connecting scheduler, flow control,
// execution queue, node registry, execution context, debugger, and profiler.
// C++20, header-only, local-first.

#include "blueprint_execution_hooks.hpp"
#include "blueprint_flow_control.hpp"
#include "blueprint_graph_scheduler.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <limits>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace mtb::blueprint {

enum class TickExecutionStatus : std::uint8_t {
    Completed,
    Paused,
    Stopped,
    Cancelled,
    BudgetExceeded,
    Failed,
    GraphNotFound
};

[[nodiscard]] constexpr std::string_view tick_execution_status_name(
    const TickExecutionStatus status) noexcept
{
    switch (status) {
    case TickExecutionStatus::Completed:
        return "Completed";
    case TickExecutionStatus::Paused:
        return "Paused";
    case TickExecutionStatus::Stopped:
        return "Stopped";
    case TickExecutionStatus::Cancelled:
        return "Cancelled";
    case TickExecutionStatus::BudgetExceeded:
        return "BudgetExceeded";
    case TickExecutionStatus::Failed:
        return "Failed";
    case TickExecutionStatus::GraphNotFound:
        return "GraphNotFound";
    }
    return "Unknown";
}

struct RuntimeExecutorOptions {
    bool register_standard_flow_nodes = true;
    bool clear_frame_transients_on_new_tick = true;
    bool forward_previous_outputs = true;
    bool stop_on_node_failure = true;
    std::size_t max_trace_entries = 1'024U;
    std::size_t max_output_cache_nodes = 4'096U;
    ExecutionContextOptions context_options{};
    NodeRegistryOptions registry_options{};
    ExecutionQueueOptions queue_options{};
    GraphSchedulerOptions scheduler_options{};
    FlowControlOptions flow_options{};
    ProfilerOptions profiler_options{};
    std::size_t max_debug_events = 256U;
};

struct NodeExecutionRecord {
    GraphId graph_id = 0;
    NodeId node_id = 0;
    std::string node_type_id{};
    NodeExecutionStatus status = NodeExecutionStatus::Executed;
    NodeRegistryError registry_error = NodeRegistryError::None;
    std::uint32_t depth = 0;
    std::vector<RuntimeValue> outputs{};
    std::vector<NodeId> scheduled_next_nodes{};
    std::string error_message{};
};

struct GraphTickResult {
    GraphId graph_id = 0;
    std::uint64_t tick_number = 0;
    TickExecutionStatus status = TickExecutionStatus::Completed;
    std::uint32_t nodes_executed = 0;
    std::uint32_t nodes_failed = 0;
    std::size_t pending_nodes_remaining = 0;
    NodeId paused_at_node_id = 0;
    std::string stop_reason{};
    std::vector<NodeExecutionRecord> trace{};
};

struct RuntimeExecutorSnapshot {
    std::size_t registered_graphs = 0;
    std::size_t registered_node_types = 0;
    std::size_t queued_nodes = 0;
    std::size_t paused_graphs = 0;
    std::uint64_t total_ticks_executed = 0;
    std::uint64_t total_nodes_executed = 0;
    std::uint64_t total_nodes_failed = 0;
    std::uint64_t total_pauses = 0;
};

class BlueprintRuntimeExecutor final {
public:
    explicit BlueprintRuntimeExecutor(
        const RuntimeExecutorOptions& options = {})
        : options_(sanitize_options(options)),
          owned_context_(std::make_unique<BlueprintExecutionContext>(
              options_.context_options)),
          owned_registry_(std::make_unique<BlueprintNodeRegistry>(
              options_.registry_options)),
          owned_queue_(std::make_unique<BlueprintExecutionQueue>(
              options_.queue_options)),
          owned_scheduler_(std::make_unique<BlueprintGraphScheduler>(
              options_.scheduler_options)),
          owned_flow_(std::make_unique<BlueprintFlowController>(
              options_.flow_options)),
          owned_hooks_(std::make_unique<BlueprintExecutionHooks>(
              options_.max_debug_events,
              options_.profiler_options.ema_alpha,
              options_.profiler_options.max_profiles)),
          context_(*owned_context_),
          registry_(*owned_registry_),
          queue_(*owned_queue_),
          scheduler_(*owned_scheduler_),
          flow_(*owned_flow_),
          hooks_(*owned_hooks_)
    {
        if (options_.register_standard_flow_nodes) {
            (void)mtb::blueprint::register_standard_flow_nodes(
                registry_, flow_);
        }
    }

    BlueprintRuntimeExecutor(
        BlueprintNodeRegistry& external_registry,
        BlueprintExecutionHooks& external_hooks,
        const RuntimeExecutorOptions& options = {})
        : options_(sanitize_options(options)),
          owned_context_(std::make_unique<BlueprintExecutionContext>(
              options_.context_options)),
          owned_queue_(std::make_unique<BlueprintExecutionQueue>(
              options_.queue_options)),
          owned_scheduler_(std::make_unique<BlueprintGraphScheduler>(
              options_.scheduler_options)),
          owned_flow_(std::make_unique<BlueprintFlowController>(
              options_.flow_options)),
          context_(*owned_context_),
          registry_(external_registry),
          queue_(*owned_queue_),
          scheduler_(*owned_scheduler_),
          flow_(*owned_flow_),
          hooks_(external_hooks)
    {
        if (options_.register_standard_flow_nodes) {
            (void)mtb::blueprint::register_standard_flow_nodes(
                registry_, flow_);
        }
    }

    BlueprintRuntimeExecutor(const BlueprintRuntimeExecutor&) = delete;
    BlueprintRuntimeExecutor& operator=(const BlueprintRuntimeExecutor&) = delete;
    BlueprintRuntimeExecutor(BlueprintRuntimeExecutor&&) = delete;
    BlueprintRuntimeExecutor& operator=(BlueprintRuntimeExecutor&&) = delete;

    [[nodiscard]] SchedulerError register_graph(
        const BlueprintGraphDefinition& definition)
    {
        return scheduler_.register_graph(definition);
    }

    // Host must quiesce dispatch for this graph before replacing its definition.
    // Validate and publish the new definition before discarding the old runtime
    // state so a rejected replacement leaves pending work untouched.
    [[nodiscard]] SchedulerError register_or_replace_graph(
        const BlueprintGraphDefinition& definition)
    {
        const bool replacing = scheduler_.has_graph(definition.graph_id);
        const auto result = scheduler_.register_or_replace_graph(definition);
        if (replacing && result == SchedulerError::None) {
            reset_graph_runtime_state(definition.graph_id);
        }
        return result;
    }

    bool unregister_graph(const GraphId graph_id)
    {
        reset_graph_runtime_state(graph_id);
        return scheduler_.unregister_graph(graph_id);
    }

    void set_breakpoint(
        const GraphId graph_id,
        const NodeId node_id,
        const bool enabled = true)
    {
        if (enabled) {
            hooks_.debugger().add_breakpoint(graph_id, node_id);
        } else {
            hooks_.debugger().remove_breakpoint(graph_id, node_id);
        }
    }

    void pause(const GraphId graph_id, const NodeId node_id = 0U)
    {
        hooks_.pause(graph_id, node_id);
    }

    void resume(const GraphId graph_id)
    {
        hooks_.resume(graph_id);
        std::scoped_lock lock(executor_mutex_);
        stopped_graphs_.erase(graph_id);
    }

    void step_node(const GraphId graph_id)
    {
        hooks_.step_node(graph_id);
    }

    void step_graph(const GraphId graph_id)
    {
        hooks_.step_graph(graph_id);
    }

    void stop(const GraphId graph_id)
    {
        hooks_.stop(graph_id);
        if (graph_id == 0U) {
            return;
        }
        (void)scheduler_.cancel_tick(graph_id, queue_);
        flow_.clear_graph(graph_id);
        context_.clear_graph_state(graph_id);

        std::scoped_lock lock(executor_mutex_);
        paused_tasks_.erase(graph_id);
        tick_in_progress_.erase(graph_id);
        tick_numbers_.erase(graph_id);
        tick_executed_nodes_.erase(graph_id);
        erase_graph_outputs_locked(graph_id);
        stopped_graphs_.insert(graph_id);
    }

    void reset_graph_runtime_state(const GraphId graph_id)
    {
        if (graph_id == 0U) {
            return;
        }
        (void)scheduler_.cancel_tick(graph_id, queue_);
        flow_.clear_graph(graph_id);
        context_.clear_graph_state(graph_id);
        reset_debugger_for_graph(hooks_.debugger(), graph_id);

        std::scoped_lock lock(executor_mutex_);
        paused_tasks_.erase(graph_id);
        tick_in_progress_.erase(graph_id);
        tick_numbers_.erase(graph_id);
        tick_executed_nodes_.erase(graph_id);
        erase_graph_outputs_locked(graph_id);
        stopped_graphs_.erase(graph_id);
    }

    [[nodiscard]] bool has_pending_work(const GraphId graph_id) const
    {
        if (graph_id == 0U) {
            return false;
        }
        {
            std::scoped_lock lock(executor_mutex_);
            const auto it = paused_tasks_.find(graph_id);
            if (it != paused_tasks_.end() && !it->second.empty()) {
                return true;
            }
        }
        return queue_.size(graph_id) > 0U;
    }

    [[nodiscard]] GraphTickResult execute_graph_tick(
        const GraphId graph_id,
        const bool capture_trace = false)
    {
        GraphTickResult result;
        result.graph_id = graph_id;

        if (graph_id == 0U || !scheduler_.has_graph(graph_id)) {
            result.status = TickExecutionStatus::GraphNotFound;
            result.stop_reason = "Graph is not registered in scheduler";
            return result;
        }

        if (context_.is_cancelled()) {
            result.status = TickExecutionStatus::Cancelled;
            result.stop_reason = "Execution context cancelled";
            return result;
        }

        {
            std::scoped_lock lock(executor_mutex_);
            if (stopped_graphs_.contains(graph_id)) {
                result.status = TickExecutionStatus::Stopped;
                result.stop_reason = "Graph execution was stopped";
                return result;
            }
        }

        const DebuggerSnapshot initial_debug = debug_snapshot_for(graph_id);
        if (initial_debug.mode == DebugRunMode::Paused)
        {
            result.status = TickExecutionStatus::Paused;
            result.paused_at_node_id = initial_debug.current_node;
            result.pending_nodes_remaining = pending_count_for(graph_id);
            result.stop_reason = "Debugger is paused";
            return result;
        }

        bool resuming_existing_tick = false;
        std::uint64_t active_tick_number = 0U;
        std::uint64_t executed_this_tick = 0U;
        {
            std::scoped_lock lock(executor_mutex_);
            const auto tip_it = tick_in_progress_.find(graph_id);
            resuming_existing_tick =
                tip_it != tick_in_progress_.end() && tip_it->second;
            if (resuming_existing_tick) {
                active_tick_number = tick_numbers_[graph_id];
                executed_this_tick = tick_executed_nodes_[graph_id];
            }
        }

        if (!resuming_existing_tick) {
            const ContextError context_begin = context_.begin_tick(graph_id);
            if (context_begin != ContextError::None) {
                result.status = context_begin == ContextError::Cancelled
                    ? TickExecutionStatus::Cancelled
                    : TickExecutionStatus::BudgetExceeded;
                result.stop_reason = context_begin == ContextError::TickLimitExceeded
                    ? "Execution context tick limit exceeded"
                    : "Execution context could not begin tick";
                return result;
            }

            // Only clear frame variables after the context accepts the tick.
            if (options_.clear_frame_transients_on_new_tick) {
                context_.clear_variables(
                    VariableScope::FrameTransient, graph_id);
            }

            const TickScheduleSummary sched_init =
                scheduler_.begin_tick(graph_id, queue_, true);
            active_tick_number = sched_init.tick_number;

            std::scoped_lock lock(executor_mutex_);
            tick_in_progress_[graph_id] = true;
            tick_numbers_[graph_id] = active_tick_number;
            tick_executed_nodes_[graph_id] = 0U;
            erase_graph_outputs_locked(graph_id);
            total_ticks_executed_ =
                saturating_add(total_ticks_executed_, 1U);
        }
        result.tick_number = active_tick_number;

        for (;;) {
            if (context_.is_cancelled()) {
                finish_aborted_tick(graph_id);
                result.status = TickExecutionStatus::Cancelled;
                result.stop_reason = "Execution context cancelled";
                break;
            }

            const DebuggerSnapshot pre_snap = debug_snapshot_for(graph_id);
            if (is_stopped_graph(graph_id)) {
                finish_aborted_tick(graph_id);
                result.status = TickExecutionStatus::Stopped;
                result.stop_reason = "Execution stopped by debugger";
                break;
            }
            if (pre_snap.mode == DebugRunMode::Paused)
            {
                result.status = TickExecutionStatus::Paused;
                result.paused_at_node_id = pre_snap.current_node;
                result.stop_reason = "Execution paused by debugger";
                record_pause();
                break;
            }

            std::optional<QueuedNodeTask> maybe_task = pop_paused_task(graph_id);
            if (!maybe_task.has_value()) {
                maybe_task = queue_.try_dequeue(graph_id);
            }
            if (!maybe_task.has_value()) {
                finish_completed_tick(graph_id);
                result.status =
                    (result.nodes_failed > 0U && options_.stop_on_node_failure)
                    ? TickExecutionStatus::Failed
                    : TickExecutionStatus::Completed;
                break;
            }

            QueuedNodeTask task = std::move(*maybe_task);

            const FlowRoutingDecision budget = flow_.check_execution_budget(
                context_,
                task.depth,
                executed_this_tick);
            if (!budget.allowed) {
                (void)context_.set_node_state(
                    graph_id,
                    task.node_id,
                    RuntimeNodeStatus::Failed,
                    budget.reason,
                    task.sequence);
                finish_aborted_tick(graph_id);
                result.status =
                    budget.status == FlowDecisionStatus::Cancelled
                    ? TickExecutionStatus::Cancelled
                    : TickExecutionStatus::BudgetExceeded;
                result.stop_reason = budget.reason;
                break;
            }

            // Check the breakpoint once, before charging an execution step or
            // moving inputs. A parked node has not executed.
            if (hooks_.before_node(graph_id, task.node_id)) {
                const NodeId parked_node_id = task.node_id;
                push_paused_task_front(graph_id, std::move(task));
                result.status = TickExecutionStatus::Paused;
                result.paused_at_node_id =
                    debug_snapshot_for(graph_id).current_node;
                if (result.paused_at_node_id == 0U) {
                    result.paused_at_node_id = parked_node_id;
                }
                result.stop_reason = "Breakpoint or pause reached";
                record_pause();
                break;
            }

            if (context_.consume_step_budget(1U) != ContextError::None) {
                finish_aborted_tick(graph_id);
                result.status = TickExecutionStatus::BudgetExceeded;
                result.stop_reason = "ExecutionContext step budget exceeded";
                break;
            }

            std::vector<RuntimeValue> exec_inputs = std::move(task.inputs);
            if (exec_inputs.empty() &&
                options_.forward_previous_outputs &&
                task.source_node_id != 0U)
            {
                exec_inputs = lookup_cached_outputs(
                    graph_id, task.source_node_id);
            }

            (void)context_.set_node_state(
                graph_id,
                task.node_id,
                RuntimeNodeStatus::Running,
                {},
                task.sequence);

            NodeDispatchResult dispatch_res;
            NodeExecutionStatus exec_status = NodeExecutionStatus::NodeFailed;
            {
                // The breakpoint check above is already complete. Keep the
                // existing hook scope for debugger events and profiling.
                auto execution = hooks_.begin_node(graph_id, task.node_id);
                try {
                    dispatch_res = registry_.dispatch(
                        task.node_type_id,
                        graph_id,
                        task.node_id,
                        context_,
                        exec_inputs);
                    if (!dispatch_res) {
                        execution.mark_failed();
                    }
                } catch (...) {
                    execution.mark_failed();
                }
                exec_status = execution.failed()
                    ? NodeExecutionStatus::NodeFailed
                    : NodeExecutionStatus::Executed;
            }

            NodeExecutionRecord rec;
            rec.graph_id = graph_id;
            rec.node_id = task.node_id;
            rec.node_type_id = task.node_type_id;
            rec.status = exec_status;
            rec.registry_error = dispatch_res.error;
            rec.depth = task.depth;
            rec.error_message = dispatch_res.outcome.error_message;

            if (exec_status == NodeExecutionStatus::Executed) {
                ++result.nodes_executed;
                increment_nodes_executed();
                executed_this_tick = saturating_add(executed_this_tick, 1U);
                {
                    std::scoped_lock lock(executor_mutex_);
                    tick_executed_nodes_[graph_id] = executed_this_tick;
                }
                (void)context_.set_node_state(
                    graph_id,
                    task.node_id,
                    RuntimeNodeStatus::Completed,
                    {},
                    task.sequence);

                if (options_.forward_previous_outputs) {
                    store_cached_outputs(
                        graph_id, task.node_id, dispatch_res.outcome.outputs);
                }

                const std::span<const RuntimeValue> forward_span =
                    options_.forward_previous_outputs
                    ? std::span<const RuntimeValue>(dispatch_res.outcome.outputs)
                    : std::span<const RuntimeValue>{};

                const bool follow_static =
                    !dispatch_res.outcome.explicit_routing &&
                    dispatch_res.outcome.next_nodes.empty();
                const auto sched_summary = scheduler_.on_node_completed(
                    graph_id,
                    task.node_id,
                    queue_,
                    dispatch_res.outcome.next_nodes,
                    follow_static,
                    task.depth,
                    forward_span);

                rec.outputs = std::move(dispatch_res.outcome.outputs);
                rec.scheduled_next_nodes = sched_summary.scheduled_nodes;
            } else {
                ++result.nodes_failed;
                increment_nodes_failed();
                (void)context_.set_node_state(
                    graph_id,
                    task.node_id,
                    RuntimeNodeStatus::Failed,
                    dispatch_res.outcome.error_message,
                    task.sequence);

                if (capture_trace &&
                    result.trace.size() < options_.max_trace_entries)
                {
                    result.trace.push_back(std::move(rec));
                }

                if (options_.stop_on_node_failure) {
                    finish_aborted_tick(graph_id);
                    result.status = TickExecutionStatus::Failed;
                    result.stop_reason =
                        dispatch_res.outcome.error_message.empty()
                        ? "Node execution failed"
                        : dispatch_res.outcome.error_message;
                    break;
                }
                continue;
            }

            if (capture_trace &&
                result.trace.size() < options_.max_trace_entries)
            {
                result.trace.push_back(std::move(rec));
            }

            const DebuggerSnapshot post_snap = debug_snapshot_for(graph_id);
            if (is_stopped_graph(graph_id)) {
                finish_aborted_tick(graph_id);
                result.status = TickExecutionStatus::Stopped;
                result.stop_reason = "Stopped after node execution";
                break;
            }
            if (post_snap.mode == DebugRunMode::Paused)
            {
                if (pending_count_for(graph_id) == 0U) {
                    finish_completed_tick(graph_id);
                    result.status =
                        (result.nodes_failed > 0U &&
                         options_.stop_on_node_failure)
                        ? TickExecutionStatus::Failed
                        : TickExecutionStatus::Completed;
                } else {
                    result.status = TickExecutionStatus::Paused;
                    result.paused_at_node_id = task.node_id;
                    result.stop_reason = "Paused after step";
                    record_pause();
                }
                break;
            }
        }

        result.pending_nodes_remaining = pending_count_for(graph_id);
        return result;
    }

    [[nodiscard]] RuntimeExecutorSnapshot snapshot() const
    {
        const auto sched_snap = scheduler_.snapshot();
        const auto queue_snap = queue_.snapshot();
        std::scoped_lock lock(executor_mutex_);
        std::size_t paused_count = 0U;
        for (const auto& [gid, tip] : tick_in_progress_) {
            (void)gid;
            if (tip) {
                ++paused_count;
            }
        }
        return RuntimeExecutorSnapshot{
            sched_snap.graph_count,
            registry_.size(),
            queue_snap.pending_count,
            paused_count,
            total_ticks_executed_,
            total_nodes_executed_,
            total_nodes_failed_,
            total_pauses_
        };
    }

    [[nodiscard]] BlueprintExecutionContext& context() noexcept
    {
        return context_;
    }

    [[nodiscard]] const BlueprintExecutionContext& context() const noexcept
    {
        return context_;
    }

    [[nodiscard]] BlueprintNodeRegistry& registry() noexcept
    {
        return registry_;
    }

    [[nodiscard]] const BlueprintNodeRegistry& registry() const noexcept
    {
        return registry_;
    }

    [[nodiscard]] BlueprintExecutionQueue& queue() noexcept
    {
        return queue_;
    }

    [[nodiscard]] const BlueprintExecutionQueue& queue() const noexcept
    {
        return queue_;
    }

    [[nodiscard]] BlueprintGraphScheduler& scheduler() noexcept
    {
        return scheduler_;
    }

    [[nodiscard]] const BlueprintGraphScheduler& scheduler() const noexcept
    {
        return scheduler_;
    }

    [[nodiscard]] BlueprintFlowController& flow_controller() noexcept
    {
        return flow_;
    }

    [[nodiscard]] const BlueprintFlowController& flow_controller() const noexcept
    {
        return flow_;
    }

    [[nodiscard]] BlueprintExecutionHooks& hooks() noexcept
    {
        return hooks_;
    }

    [[nodiscard]] const BlueprintExecutionHooks& hooks() const noexcept
    {
        return hooks_;
    }

    [[nodiscard]] BlueprintDebugger& debugger() noexcept
    {
        return hooks_.debugger();
    }

    [[nodiscard]] const BlueprintDebugger& debugger() const noexcept
    {
        return hooks_.debugger();
    }

    [[nodiscard]] BlueprintProfiler& profiler() noexcept
    {
        return hooks_.profiler();
    }

    [[nodiscard]] const BlueprintProfiler& profiler() const noexcept
    {
        return hooks_.profiler();
    }

    [[nodiscard]] RuntimeExecutorOptions options() const noexcept
    {
        return options_;
    }

private:
    struct OutputKey {
        GraphId graph_id = 0;
        NodeId node_id = 0;

        bool operator==(const OutputKey&) const noexcept = default;
    };

    struct OutputKeyHash {
        [[nodiscard]] std::size_t operator()(
            const OutputKey& key) const noexcept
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

    [[nodiscard]] static RuntimeExecutorOptions sanitize_options(
        RuntimeExecutorOptions opts) noexcept
    {
        if (opts.max_trace_entries == 0U) {
            opts.max_trace_entries = 1U;
        }
        if (opts.max_output_cache_nodes == 0U) {
            opts.max_output_cache_nodes = 1U;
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

    [[nodiscard]] std::size_t pending_count_for(const GraphId graph_id) const
    {
        std::size_t parked = 0U;
        {
            std::scoped_lock lock(executor_mutex_);
            if (const auto it = paused_tasks_.find(graph_id);
                it != paused_tasks_.end())
            {
                parked = it->second.size();
            }
        }
        return parked + queue_.size(graph_id);
    }

    [[nodiscard]] std::optional<QueuedNodeTask> pop_paused_task(
        const GraphId graph_id)
    {
        std::scoped_lock lock(executor_mutex_);
        const auto it = paused_tasks_.find(graph_id);
        if (it == paused_tasks_.end() || it->second.empty()) {
            return std::nullopt;
        }
        QueuedNodeTask front = std::move(it->second.front());
        it->second.pop_front();
        if (it->second.empty()) {
            paused_tasks_.erase(it);
        }
        return front;
    }

    void push_paused_task_front(const GraphId graph_id, QueuedNodeTask task)
    {
        std::scoped_lock lock(executor_mutex_);
        paused_tasks_[graph_id].push_front(std::move(task));
    }

    template<class Debugger>
    static void reset_debugger_for_graph(Debugger& debugger, GraphId graph_id)
    {
        if constexpr (requires { debugger.clear_graph_state(graph_id); }) {
            debugger.clear_graph_state(graph_id);
        } else if constexpr (requires { debugger.snapshot(graph_id); }) {
            // The legacy debugger cannot erase individual graph history.
            // Restore run mode without touching other graphs or breakpoints.
            if (debugger.snapshot(graph_id).mode != DebugRunMode::Running) {
                debugger.resume(graph_id);
            }
        } else if (debugger.snapshot().graph_id == graph_id) {
            debugger.resume(graph_id);
        }
    }

    template<class Debugger>
    [[nodiscard]] static DebuggerSnapshot debugger_snapshot_for(
        const Debugger& debugger, const GraphId graph_id)
    {
        if constexpr (requires { debugger.snapshot(graph_id); }) {
            return debugger.snapshot(graph_id);
        } else {
            auto snapshot = debugger.snapshot();
            return snapshot.graph_id == graph_id ? snapshot : DebuggerSnapshot{};
        }
    }

    [[nodiscard]] DebuggerSnapshot debug_snapshot_for(
        const GraphId graph_id) const
    {
        return debugger_snapshot_for(hooks_.debugger(), graph_id);
    }

    [[nodiscard]] bool is_stopped_graph(const GraphId graph_id) const
    {
        std::scoped_lock lock(executor_mutex_);
        return stopped_graphs_.contains(graph_id);
    }

    void finish_completed_tick(const GraphId graph_id)
    {
        context_.end_tick();
        hooks_.graph_tick_finished(graph_id);
        std::scoped_lock lock(executor_mutex_);
        tick_in_progress_[graph_id] = false;
        tick_executed_nodes_.erase(graph_id);
        paused_tasks_.erase(graph_id);
    }

    void finish_aborted_tick(const GraphId graph_id)
    {
        (void)scheduler_.cancel_tick(graph_id, queue_);
        context_.end_tick();
        std::scoped_lock lock(executor_mutex_);
        tick_in_progress_[graph_id] = false;
        tick_executed_nodes_.erase(graph_id);
        paused_tasks_.erase(graph_id);
    }

    [[nodiscard]] std::vector<RuntimeValue> lookup_cached_outputs(
        const GraphId graph_id,
        const NodeId node_id) const
    {
        std::scoped_lock lock(executor_mutex_);
        const auto it = tick_outputs_.find(OutputKey{graph_id, node_id});
        if (it == tick_outputs_.end()) {
            return {};
        }
        return it->second;
    }

    void store_cached_outputs(
        const GraphId graph_id,
        const NodeId node_id,
        const std::vector<RuntimeValue>& outputs)
    {
        std::scoped_lock lock(executor_mutex_);
        if (tick_outputs_.size() >= options_.max_output_cache_nodes &&
            tick_outputs_.find(OutputKey{graph_id, node_id}) ==
                tick_outputs_.end())
        {
            return;
        }
        tick_outputs_[OutputKey{graph_id, node_id}] = outputs;
    }

    void erase_graph_outputs_locked(const GraphId graph_id)
    {
        for (auto it = tick_outputs_.begin(); it != tick_outputs_.end();) {
            if (it->first.graph_id == graph_id) {
                it = tick_outputs_.erase(it);
            } else {
                ++it;
            }
        }
    }

    void increment_nodes_executed() noexcept
    {
        std::scoped_lock lock(executor_mutex_);
        total_nodes_executed_ = saturating_add(total_nodes_executed_, 1U);
    }

    void increment_nodes_failed() noexcept
    {
        std::scoped_lock lock(executor_mutex_);
        total_nodes_failed_ = saturating_add(total_nodes_failed_, 1U);
    }

    void record_pause() noexcept
    {
        std::scoped_lock lock(executor_mutex_);
        total_pauses_ = saturating_add(total_pauses_, 1U);
    }

    RuntimeExecutorOptions options_{};
    std::unique_ptr<BlueprintExecutionContext> owned_context_;
    std::unique_ptr<BlueprintNodeRegistry> owned_registry_;
    std::unique_ptr<BlueprintExecutionQueue> owned_queue_;
    std::unique_ptr<BlueprintGraphScheduler> owned_scheduler_;
    std::unique_ptr<BlueprintFlowController> owned_flow_;
    std::unique_ptr<BlueprintExecutionHooks> owned_hooks_;

    BlueprintExecutionContext& context_;
    BlueprintNodeRegistry& registry_;
    BlueprintExecutionQueue& queue_;
    BlueprintGraphScheduler& scheduler_;
    BlueprintFlowController& flow_;
    BlueprintExecutionHooks& hooks_;

    mutable std::mutex executor_mutex_;
    std::unordered_map<GraphId, std::deque<QueuedNodeTask>> paused_tasks_{};
    std::unordered_map<GraphId, bool> tick_in_progress_{};
    std::unordered_map<GraphId, std::uint64_t> tick_numbers_{};
    std::unordered_map<GraphId, std::uint64_t> tick_executed_nodes_{};
    std::unordered_map<OutputKey, std::vector<RuntimeValue>, OutputKeyHash>
        tick_outputs_{};
    std::unordered_set<GraphId> stopped_graphs_{};
    std::uint64_t total_ticks_executed_ = 0U;
    std::uint64_t total_nodes_executed_ = 0U;
    std::uint64_t total_nodes_failed_ = 0U;
    std::uint64_t total_pauses_ = 0U;
};

} // namespace mtb::blueprint
