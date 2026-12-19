#pragma once
// Shared Core Blueprint dependency ordering and graph scheduler.
// C++20, header-only, local-first.

#include "blueprint_execution_queue.hpp"
#include "blueprint_node_registry.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <mutex>
#include <optional>
#include <queue>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace mtb::blueprint {

enum class GraphEdgeKind : std::uint8_t {
    Execution,
    DataDependency,
    SoftDependency
};

[[nodiscard]] constexpr std::string_view graph_edge_kind_name(
    const GraphEdgeKind kind) noexcept
{
    switch (kind) {
    case GraphEdgeKind::Execution:
        return "Execution";
    case GraphEdgeKind::DataDependency:
        return "DataDependency";
    case GraphEdgeKind::SoftDependency:
        return "SoftDependency";
    }
    return "Unknown";
}

enum class DependencyFilter : std::uint8_t {
    AllEnabled,
    DataDependenciesOnly,
    ExecutionOnly
};

enum class SchedulerError : std::uint8_t {
    None,
    InvalidArgument,
    GraphNotFound,
    GraphAlreadyRegistered,
    CapacityExceeded,
    CycleDetected
};

[[nodiscard]] constexpr std::string_view scheduler_error_name(
    const SchedulerError err) noexcept
{
    switch (err) {
    case SchedulerError::None:
        return "None";
    case SchedulerError::InvalidArgument:
        return "InvalidArgument";
    case SchedulerError::GraphNotFound:
        return "GraphNotFound";
    case SchedulerError::GraphAlreadyRegistered:
        return "GraphAlreadyRegistered";
    case SchedulerError::CapacityExceeded:
        return "CapacityExceeded";
    case SchedulerError::CycleDetected:
        return "CycleDetected";
    }
    return "Unknown";
}

enum class ScheduleStatus : std::uint8_t {
    Scheduled,
    GraphNotFound,
    NodeNotFound,
    NodeDisabled,
    WaitingOnDependencies,
    InvocationLimitReached,
    QueueRejected
};

[[nodiscard]] constexpr std::string_view schedule_status_name(
    const ScheduleStatus status) noexcept
{
    switch (status) {
    case ScheduleStatus::Scheduled:
        return "Scheduled";
    case ScheduleStatus::GraphNotFound:
        return "GraphNotFound";
    case ScheduleStatus::NodeNotFound:
        return "NodeNotFound";
    case ScheduleStatus::NodeDisabled:
        return "NodeDisabled";
    case ScheduleStatus::WaitingOnDependencies:
        return "WaitingOnDependencies";
    case ScheduleStatus::InvocationLimitReached:
        return "InvocationLimitReached";
    case ScheduleStatus::QueueRejected:
        return "QueueRejected";
    }
    return "Unknown";
}

struct ScheduledNodeSpec {
    NodeId node_id = 0;
    std::string node_type_id{};
    StudioDomain domain = StudioDomain::Core;
    ExecutionPriority priority = ExecutionPriority::Normal;
    bool entry_point = false;
    bool enabled = true;
    std::uint32_t max_invocations_per_tick = 1U;
    std::vector<RuntimeValue> static_inputs{};
};

struct GraphEdge {
    NodeId from_node = 0;
    NodeId to_node = 0;
    GraphEdgeKind kind = GraphEdgeKind::Execution;
    std::uint32_t delay_ticks = 0;
    bool enabled = true;
};

struct BlueprintGraphDefinition {
    GraphId graph_id = 0;
    StudioDomain domain = StudioDomain::Core;
    std::vector<ScheduledNodeSpec> nodes{};
    std::vector<GraphEdge> edges{};
};

struct GraphSchedulerOptions {
    std::size_t max_graphs = 1'024U;
    std::size_t max_nodes_per_graph = 4'096U;
    std::size_t max_edges_per_graph = 16'384U;
    std::size_t max_type_id_bytes = 128U;
    std::uint32_t default_max_invocations_per_tick = 1'024U;
    bool reject_data_cycles_on_register = true;
};

struct TopologicalOrderResult {
    bool acyclic = true;
    std::vector<NodeId> order{};
    std::vector<NodeId> cycle_nodes{};
};

struct ScheduleNodeResult {
    ScheduleStatus status = ScheduleStatus::Scheduled;
    EnqueueResult enqueue_result{};

    [[nodiscard]] explicit operator bool() const noexcept
    {
        return status == ScheduleStatus::Scheduled;
    }
};

struct TickScheduleSummary {
    GraphId graph_id = 0;
    std::uint64_t tick_number = 0;
    std::size_t entry_nodes_enqueued = 0;
    std::size_t delayed_woken_count = 0;
    std::size_t waiting_count = 0;
    std::size_t failed_count = 0;
};

struct NodeCompletionScheduleSummary {
    std::vector<NodeId> scheduled_nodes{};
    std::vector<NodeId> deferred_nodes{};
    std::vector<NodeId> blocked_nodes{};
    std::vector<NodeId> skipped_nodes{};
};

struct GraphSchedulerSnapshot {
    std::size_t graph_count = 0;
    std::size_t total_nodes = 0;
    std::size_t total_edges = 0;
    std::uint64_t total_scheduled = 0;
    std::uint64_t total_completed = 0;
    std::uint64_t total_deferred = 0;
    std::uint64_t total_limit_blocked = 0;
    std::uint64_t total_queue_rejected = 0;
};

class BlueprintGraphScheduler final {
public:
    explicit BlueprintGraphScheduler(
        const GraphSchedulerOptions& options = {}) noexcept
        : options_(sanitize_options(options))
    {
    }

    BlueprintGraphScheduler(const BlueprintGraphScheduler&) = delete;
    BlueprintGraphScheduler& operator=(const BlueprintGraphScheduler&) = delete;
    BlueprintGraphScheduler(BlueprintGraphScheduler&&) = delete;
    BlueprintGraphScheduler& operator=(BlueprintGraphScheduler&&) = delete;

    [[nodiscard]] SchedulerError register_graph(
        const BlueprintGraphDefinition& definition)
    {
        return register_graph_impl(definition, false);
    }

    [[nodiscard]] SchedulerError register_or_replace_graph(
        const BlueprintGraphDefinition& definition)
    {
        return register_graph_impl(definition, true);
    }

    bool unregister_graph(const GraphId graph_id)
    {
        if (graph_id == 0U) {
            return false;
        }
        std::scoped_lock lock(mutex_);
        return graphs_.erase(graph_id) > 0U;
    }

    [[nodiscard]] bool has_graph(const GraphId graph_id) const
    {
        if (graph_id == 0U) {
            return false;
        }
        std::scoped_lock lock(mutex_);
        return graphs_.find(graph_id) != graphs_.end();
    }

    bool set_node_enabled(
        const GraphId graph_id,
        const NodeId node_id,
        const bool enabled)
    {
        if (graph_id == 0U || node_id == 0U) {
            return false;
        }
        std::scoped_lock lock(mutex_);
        const auto git = graphs_.find(graph_id);
        if (git == graphs_.end()) {
            return false;
        }
        const auto nit = git->second.nodes.find(node_id);
        if (nit == git->second.nodes.end()) {
            return false;
        }
        nit->second.spec.enabled = enabled;
        return true;
    }

    [[nodiscard]] std::optional<TopologicalOrderResult> compute_topological_order(
        const GraphId graph_id,
        const DependencyFilter filter = DependencyFilter::AllEnabled) const
    {
        if (graph_id == 0U) {
            return std::nullopt;
        }
        std::scoped_lock lock(mutex_);
        const auto git = graphs_.find(graph_id);
        if (git == graphs_.end()) {
            return std::nullopt;
        }
        return compute_topological_order_locked(git->second, filter);
    }

    [[nodiscard]] TickScheduleSummary begin_tick(
        const GraphId graph_id,
        BlueprintExecutionQueue& queue,
        const bool advance_delayed = true)
    {
        TickScheduleSummary summary;
        summary.graph_id = graph_id;
        if (graph_id == 0U) {
            return summary;
        }

        std::scoped_lock lock(mutex_);
        const auto git = graphs_.find(graph_id);
        if (git == graphs_.end()) {
            return summary;
        }

        // Only an accepted graph tick can advance its delayed queue entries.
        // Hold the scheduler lock through the existing scheduler-to-queue call
        // so registration cannot change between validation and advancement.
        if (advance_delayed) {
            summary.delayed_woken_count = queue.advance_tick(graph_id);
        }

        auto& graph = git->second;
        graph.current_tick = saturating_add(graph.current_tick, 1U);
        graph.invocations_this_tick.clear();
        graph.completed_this_tick.clear();
        graph.waiting_for_data.clear();
        summary.tick_number = graph.current_tick;

        std::vector<NodeId> entries;
        for (const auto& [nid, entry] : graph.nodes) {
            if (entry.spec.enabled && entry.spec.entry_point) {
                entries.push_back(nid);
            }
        }

        std::ranges::sort(
            entries,
            [&graph](const NodeId a, const NodeId b) {
                const auto& na = graph.nodes.at(a).spec;
                const auto& nb = graph.nodes.at(b).spec;
                const auto pa = static_cast<std::uint8_t>(na.priority);
                const auto pb = static_cast<std::uint8_t>(nb.priority);
                if (pa != pb) {
                    return pa > pb;
                }
                return a < b;
            });

        for (const NodeId entry_id : entries) {
            const auto res = schedule_node_locked(
                graph,
                entry_id,
                queue,
                {},
                0U,
                0U,
                0U,
                std::nullopt);
            if (res.status == ScheduleStatus::Scheduled) {
                ++summary.entry_nodes_enqueued;
            } else if (res.status == ScheduleStatus::WaitingOnDependencies) {
                ++summary.waiting_count;
            } else if (res.status != ScheduleStatus::NodeDisabled) {
                ++summary.failed_count;
            }
        }

        return summary;
    }

    [[nodiscard]] ScheduleNodeResult schedule_node(
        const GraphId graph_id,
        const NodeId node_id,
        BlueprintExecutionQueue& queue,
        std::vector<RuntimeValue> inputs = {},
        const NodeId source_node_id = 0U,
        const std::uint32_t depth = 0U,
        const std::uint32_t delay_ticks = 0U,
        const std::optional<ExecutionPriority> priority_override = std::nullopt)
    {
        if (graph_id == 0U || node_id == 0U) {
            return ScheduleNodeResult{ScheduleStatus::NodeNotFound, {}};
        }

        std::scoped_lock lock(mutex_);
        const auto git = graphs_.find(graph_id);
        if (git == graphs_.end()) {
            return ScheduleNodeResult{ScheduleStatus::GraphNotFound, {}};
        }

        return schedule_node_locked(
            git->second,
            node_id,
            queue,
            std::move(inputs),
            source_node_id,
            depth,
            delay_ticks,
            priority_override);
    }

    [[nodiscard]] NodeCompletionScheduleSummary on_node_completed(
        const GraphId graph_id,
        const NodeId completed_node_id,
        BlueprintExecutionQueue& queue,
        const std::span<const NodeId> explicit_next_nodes = {},
        const bool follow_static_execution_edges = true,
        const std::uint32_t current_depth = 0U,
        const std::span<const RuntimeValue> forward_inputs = {})
    {
        NodeCompletionScheduleSummary summary;
        if (graph_id == 0U || completed_node_id == 0U) {
            return summary;
        }

        std::scoped_lock lock(mutex_);
        const auto git = graphs_.find(graph_id);
        if (git == graphs_.end()) {
            return summary;
        }

        auto& graph = git->second;
        if (graph.nodes.find(completed_node_id) == graph.nodes.end()) {
            return summary;
        }

        graph.completed_this_tick.insert(completed_node_id);
        total_completed_ = saturating_add(total_completed_, 1U);

        const std::uint32_t next_depth = current_depth ==
                (std::numeric_limits<std::uint32_t>::max)()
            ? current_depth
            : current_depth + 1U;

        // 1. Wake any nodes deferred on data dependencies satisfied by this node
        const auto completed_it = graph.nodes.find(completed_node_id);
        if (completed_it != graph.nodes.end()) {
            for (const NodeId dep_target : completed_it->second.data_dependents) {
                const auto wit = graph.waiting_for_data.find(dep_target);
                if (wit == graph.waiting_for_data.end()) {
                    continue;
                }
                if (data_dependencies_satisfied_locked(graph, dep_target)) {
                    PendingTrigger trigger = std::move(wit->second);
                    graph.waiting_for_data.erase(wit);
                    const auto res = schedule_node_locked(
                        graph,
                        dep_target,
                        queue,
                        std::move(trigger.inputs),
                        trigger.source_node_id,
                        trigger.depth,
                        trigger.delay_ticks,
                        trigger.priority_override);
                    record_outcome(dep_target, res.status, summary);
                }
            }
        }

        // 2. Trigger explicit downstream nodes if supplied; otherwise static edges
        if (!explicit_next_nodes.empty()) {
            for (const NodeId target_id : explicit_next_nodes) {
                std::uint32_t edge_delay = 0U;
                if (completed_it != graph.nodes.end()) {
                    for (const auto& edge : completed_it->second.execution_edges) {
                        if (edge.to_node == target_id && edge.enabled) {
                            edge_delay = edge.delay_ticks;
                            break;
                        }
                    }
                }
                std::vector<RuntimeValue> inputs_copy(
                    forward_inputs.begin(), forward_inputs.end());
                const auto res = schedule_node_locked(
                    graph,
                    target_id,
                    queue,
                    std::move(inputs_copy),
                    completed_node_id,
                    next_depth,
                    edge_delay,
                    std::nullopt);
                record_outcome(target_id, res.status, summary);
            }
        } else if (follow_static_execution_edges &&
                   completed_it != graph.nodes.end())
        {
            for (const auto& edge : completed_it->second.execution_edges) {
                if (!edge.enabled) {
                    continue;
                }
                std::vector<RuntimeValue> inputs_copy(
                    forward_inputs.begin(), forward_inputs.end());
                const auto res = schedule_node_locked(
                    graph,
                    edge.to_node,
                    queue,
                    std::move(inputs_copy),
                    completed_node_id,
                    next_depth,
                    edge.delay_ticks,
                    std::nullopt);
                record_outcome(edge.to_node, res.status, summary);
            }
        }

        return summary;
    }

    std::size_t cancel_tick(
        const GraphId graph_id,
        BlueprintExecutionQueue& queue)
    {
        const std::size_t cancelled = queue.cancel_graph(graph_id);
        if (graph_id == 0U) {
            return cancelled;
        }
        std::scoped_lock lock(mutex_);
        const auto git = graphs_.find(graph_id);
        if (git != graphs_.end()) {
            git->second.waiting_for_data.clear();
        }
        return cancelled;
    }

    [[nodiscard]] std::uint32_t invocations_in_current_tick(
        const GraphId graph_id,
        const NodeId node_id) const
    {
        if (graph_id == 0U || node_id == 0U) {
            return 0U;
        }
        std::scoped_lock lock(mutex_);
        const auto git = graphs_.find(graph_id);
        if (git == graphs_.end()) {
            return 0U;
        }
        const auto it = git->second.invocations_this_tick.find(node_id);
        return it == git->second.invocations_this_tick.end() ? 0U : it->second;
    }

    [[nodiscard]] bool is_node_completed_in_tick(
        const GraphId graph_id,
        const NodeId node_id) const
    {
        if (graph_id == 0U || node_id == 0U) {
            return false;
        }
        std::scoped_lock lock(mutex_);
        const auto git = graphs_.find(graph_id);
        if (git == graphs_.end()) {
            return false;
        }
        return git->second.completed_this_tick.find(node_id) !=
            git->second.completed_this_tick.end();
    }

    [[nodiscard]] std::size_t waiting_node_count(const GraphId graph_id) const
    {
        if (graph_id == 0U) {
            return 0U;
        }
        std::scoped_lock lock(mutex_);
        const auto git = graphs_.find(graph_id);
        if (git == graphs_.end()) {
            return 0U;
        }
        return git->second.waiting_for_data.size();
    }

    [[nodiscard]] std::size_t graph_count() const
    {
        std::scoped_lock lock(mutex_);
        return graphs_.size();
    }

    void clear()
    {
        std::scoped_lock lock(mutex_);
        graphs_.clear();
        total_scheduled_ = 0U;
        total_completed_ = 0U;
        total_deferred_ = 0U;
        total_limit_blocked_ = 0U;
        total_queue_rejected_ = 0U;
    }

    [[nodiscard]] GraphSchedulerSnapshot snapshot() const
    {
        std::scoped_lock lock(mutex_);
        std::size_t node_sum = 0U;
        std::size_t edge_sum = 0U;
        for (const auto& [gid, graph] : graphs_) {
            (void)gid;
            node_sum += graph.nodes.size();
            edge_sum += graph.edge_count;
        }
        return GraphSchedulerSnapshot{
            graphs_.size(),
            node_sum,
            edge_sum,
            total_scheduled_,
            total_completed_,
            total_deferred_,
            total_limit_blocked_,
            total_queue_rejected_
        };
    }

    [[nodiscard]] GraphSchedulerOptions options() const noexcept
    {
        return options_;
    }

private:
    struct PendingTrigger {
        std::vector<RuntimeValue> inputs{};
        NodeId source_node_id = 0;
        std::uint32_t depth = 0;
        std::uint32_t delay_ticks = 0;
        std::optional<ExecutionPriority> priority_override{};
    };

    struct NodeEntry {
        ScheduledNodeSpec spec{};
        std::vector<GraphEdge> execution_edges{};
        std::vector<NodeId> data_prerequisites{};
        std::vector<NodeId> data_dependents{};
        std::vector<NodeId> soft_prerequisites{};
    };

    struct GraphEntry {
        GraphId graph_id = 0;
        StudioDomain domain = StudioDomain::Core;
        std::unordered_map<NodeId, NodeEntry> nodes{};
        std::vector<GraphEdge> all_edges{};
        std::size_t edge_count = 0U;
        std::uint64_t current_tick = 0U;
        std::unordered_map<NodeId, std::uint32_t> invocations_this_tick{};
        std::unordered_set<NodeId> completed_this_tick{};
        std::unordered_map<NodeId, PendingTrigger> waiting_for_data{};
    };

    [[nodiscard]] static GraphSchedulerOptions sanitize_options(
        GraphSchedulerOptions opts) noexcept
    {
        if (opts.max_graphs == 0U) {
            opts.max_graphs = 1U;
        }
        if (opts.max_nodes_per_graph == 0U) {
            opts.max_nodes_per_graph = 1U;
        }
        if (opts.max_edges_per_graph == 0U) {
            opts.max_edges_per_graph = 1U;
        }
        if (opts.max_type_id_bytes == 0U) {
            opts.max_type_id_bytes = 128U;
        }
        if (opts.default_max_invocations_per_tick == 0U) {
            opts.default_max_invocations_per_tick = 1U;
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

    static void record_outcome(
        const NodeId target_id,
        const ScheduleStatus status,
        NodeCompletionScheduleSummary& summary)
    {
        switch (status) {
        case ScheduleStatus::Scheduled:
            summary.scheduled_nodes.push_back(target_id);
            break;
        case ScheduleStatus::WaitingOnDependencies:
            summary.deferred_nodes.push_back(target_id);
            break;
        case ScheduleStatus::InvocationLimitReached:
        case ScheduleStatus::QueueRejected:
            summary.blocked_nodes.push_back(target_id);
            break;
        case ScheduleStatus::GraphNotFound:
        case ScheduleStatus::NodeNotFound:
        case ScheduleStatus::NodeDisabled:
            summary.skipped_nodes.push_back(target_id);
            break;
        }
    }

    [[nodiscard]] SchedulerError register_graph_impl(
        const BlueprintGraphDefinition& definition,
        const bool allow_replace)
    {
        if (definition.graph_id == 0U) {
            return SchedulerError::InvalidArgument;
        }
        if (definition.nodes.size() > options_.max_nodes_per_graph ||
            definition.edges.size() > options_.max_edges_per_graph)
        {
            return SchedulerError::CapacityExceeded;
        }

        GraphEntry built;
        built.graph_id = definition.graph_id;
        built.domain = definition.domain;
        built.nodes.reserve(definition.nodes.size());

        for (const auto& node : definition.nodes) {
            if (node.node_id == 0U ||
                node.node_type_id.size() > options_.max_type_id_bytes)
            {
                return SchedulerError::InvalidArgument;
            }
            if (built.nodes.find(node.node_id) != built.nodes.end()) {
                return SchedulerError::InvalidArgument;
            }
            NodeEntry entry;
            entry.spec = node;
            if (entry.spec.max_invocations_per_tick == 0U) {
                entry.spec.max_invocations_per_tick = 1U;
            } else if (entry.spec.max_invocations_per_tick >
                       options_.default_max_invocations_per_tick)
            {
                entry.spec.max_invocations_per_tick =
                    options_.default_max_invocations_per_tick;
            }
            built.nodes.emplace(node.node_id, std::move(entry));
        }

        built.all_edges.reserve(definition.edges.size());
        for (const auto& edge : definition.edges) {
            if (edge.from_node == 0U || edge.to_node == 0U) {
                return SchedulerError::InvalidArgument;
            }
            const auto from_it = built.nodes.find(edge.from_node);
            const auto to_it = built.nodes.find(edge.to_node);
            if (from_it == built.nodes.end() || to_it == built.nodes.end()) {
                return SchedulerError::InvalidArgument;
            }
            if (edge.from_node == edge.to_node &&
                edge.kind == GraphEdgeKind::DataDependency &&
                edge.enabled)
            {
                return SchedulerError::CycleDetected;
            }

            built.all_edges.push_back(edge);
            if (edge.enabled) {
                if (edge.kind == GraphEdgeKind::Execution) {
                    from_it->second.execution_edges.push_back(edge);
                } else if (edge.kind == GraphEdgeKind::DataDependency) {
                    from_it->second.data_dependents.push_back(edge.to_node);
                    to_it->second.data_prerequisites.push_back(edge.from_node);
                } else {
                    to_it->second.soft_prerequisites.push_back(edge.from_node);
                }
            }
        }
        built.edge_count = definition.edges.size();

        for (auto& [nid, entry] : built.nodes) {
            (void)nid;
            std::ranges::sort(
                entry.execution_edges,
                [&built](const GraphEdge& a, const GraphEdge& b) {
                    const auto pa = static_cast<std::uint8_t>(
                        built.nodes.at(a.to_node).spec.priority);
                    const auto pb = static_cast<std::uint8_t>(
                        built.nodes.at(b.to_node).spec.priority);
                    if (pa != pb) {
                        return pa > pb;
                    }
                    return a.to_node < b.to_node;
                });
        }

        if (options_.reject_data_cycles_on_register) {
            const auto topo = compute_topological_order_locked(
                built, DependencyFilter::DataDependenciesOnly);
            if (!topo.acyclic) {
                return SchedulerError::CycleDetected;
            }
        }

        std::scoped_lock lock(mutex_);
        const auto existing = graphs_.find(definition.graph_id);
        if (existing != graphs_.end()) {
            if (!allow_replace) {
                return SchedulerError::GraphAlreadyRegistered;
            }
            existing->second = std::move(built);
            return SchedulerError::None;
        }

        if (graphs_.size() >= options_.max_graphs) {
            return SchedulerError::CapacityExceeded;
        }

        graphs_.emplace(definition.graph_id, std::move(built));
        return SchedulerError::None;
    }

    [[nodiscard]] static TopologicalOrderResult compute_topological_order_locked(
        const GraphEntry& graph,
        const DependencyFilter filter)
    {
        TopologicalOrderResult res;
        if (graph.nodes.empty()) {
            return res;
        }

        std::unordered_map<NodeId, std::size_t> indegree;
        std::unordered_map<NodeId, std::vector<NodeId>> adj;
        indegree.reserve(graph.nodes.size());
        adj.reserve(graph.nodes.size());

        for (const auto& [nid, entry] : graph.nodes) {
            (void)entry;
            indegree.emplace(nid, 0U);
            adj.emplace(nid, std::vector<NodeId>{});
        }

        for (const auto& edge : graph.all_edges) {
            if (!edge.enabled) {
                continue;
            }
            if (filter == DependencyFilter::DataDependenciesOnly &&
                edge.kind != GraphEdgeKind::DataDependency)
            {
                continue;
            }
            if (filter == DependencyFilter::ExecutionOnly &&
                edge.kind != GraphEdgeKind::Execution)
            {
                continue;
            }
            adj[edge.from_node].push_back(edge.to_node);
            ++indegree[edge.to_node];
        }

        struct ReadyCmp {
            const GraphEntry* graph_ptr = nullptr;

            [[nodiscard]] bool operator()(
                const NodeId a,
                const NodeId b) const noexcept
            {
                const auto pa = static_cast<std::uint8_t>(
                    graph_ptr->nodes.at(a).spec.priority);
                const auto pb = static_cast<std::uint8_t>(
                    graph_ptr->nodes.at(b).spec.priority);
                if (pa != pb) {
                    return pa < pb; // max-heap: higher priority first
                }
                return a > b; // min NodeId first on tie
            }
        };

        std::priority_queue<NodeId, std::vector<NodeId>, ReadyCmp> ready(
            ReadyCmp{&graph});
        for (const auto& [nid, deg] : indegree) {
            if (deg == 0U) {
                ready.push(nid);
            }
        }

        res.order.reserve(graph.nodes.size());
        while (!ready.empty()) {
            const NodeId current = ready.top();
            ready.pop();
            res.order.push_back(current);

            for (const NodeId next : adj[current]) {
                auto& deg = indegree[next];
                if (deg > 0U) {
                    --deg;
                    if (deg == 0U) {
                        ready.push(next);
                    }
                }
            }
        }

        if (res.order.size() < graph.nodes.size()) {
            res.acyclic = false;
            for (const auto& [nid, deg] : indegree) {
                if (deg > 0U) {
                    res.cycle_nodes.push_back(nid);
                }
            }
            std::ranges::sort(res.cycle_nodes);
        }

        return res;
    }

    [[nodiscard]] static bool data_dependencies_satisfied_locked(
        const GraphEntry& graph,
        const NodeId node_id)
    {
        const auto nit = graph.nodes.find(node_id);
        if (nit == graph.nodes.end()) {
            return false;
        }
        for (const NodeId prereq : nit->second.data_prerequisites) {
            const auto pit = graph.nodes.find(prereq);
            if (pit == graph.nodes.end() || !pit->second.spec.enabled) {
                continue;
            }
            if (graph.completed_this_tick.find(prereq) ==
                graph.completed_this_tick.end())
            {
                return false;
            }
        }
        return true;
    }

    [[nodiscard]] ScheduleNodeResult schedule_node_locked(
        GraphEntry& graph,
        const NodeId node_id,
        BlueprintExecutionQueue& queue,
        std::vector<RuntimeValue> inputs,
        const NodeId source_node_id,
        const std::uint32_t depth,
        const std::uint32_t delay_ticks,
        const std::optional<ExecutionPriority> priority_override)
    {
        const auto nit = graph.nodes.find(node_id);
        if (nit == graph.nodes.end()) {
            return ScheduleNodeResult{ScheduleStatus::NodeNotFound, {}};
        }
        const auto& spec = nit->second.spec;
        if (!spec.enabled) {
            return ScheduleNodeResult{ScheduleStatus::NodeDisabled, {}};
        }

        auto& used = graph.invocations_this_tick[node_id];
        if (used >= spec.max_invocations_per_tick) {
            total_limit_blocked_ = saturating_add(total_limit_blocked_, 1U);
            return ScheduleNodeResult{
                ScheduleStatus::InvocationLimitReached, {}};
        }

        if (!data_dependencies_satisfied_locked(graph, node_id)) {
            PendingTrigger pending;
            pending.inputs = inputs.empty()
                ? spec.static_inputs
                : std::move(inputs);
            pending.source_node_id = source_node_id;
            pending.depth = depth;
            pending.delay_ticks = delay_ticks;
            pending.priority_override = priority_override;
            graph.waiting_for_data.insert_or_assign(node_id, std::move(pending));
            total_deferred_ = saturating_add(total_deferred_, 1U);
            return ScheduleNodeResult{
                ScheduleStatus::WaitingOnDependencies, {}};
        }

        QueuedNodeTask task;
        task.graph_id = graph.graph_id;
        task.node_id = node_id;
        task.node_type_id = spec.node_type_id;
        task.priority = priority_override.value_or(spec.priority);
        task.delay_ticks = delay_ticks;
        task.source_node_id = source_node_id;
        task.depth = depth;
        task.inputs = inputs.empty() ? spec.static_inputs : std::move(inputs);

        const EnqueueResult enq = queue.enqueue(std::move(task));
        if (!enq) {
            total_queue_rejected_ = saturating_add(total_queue_rejected_, 1U);
            return ScheduleNodeResult{ScheduleStatus::QueueRejected, enq};
        }

        ++used;
        total_scheduled_ = saturating_add(total_scheduled_, 1U);
        return ScheduleNodeResult{ScheduleStatus::Scheduled, enq};
    }

    mutable std::mutex mutex_;
    GraphSchedulerOptions options_{};
    std::unordered_map<GraphId, GraphEntry> graphs_{};
    std::uint64_t total_scheduled_ = 0U;
    std::uint64_t total_completed_ = 0U;
    std::uint64_t total_deferred_ = 0U;
    std::uint64_t total_limit_blocked_ = 0U;
    std::uint64_t total_queue_rejected_ = 0U;
};

} // namespace mtb::blueprint
