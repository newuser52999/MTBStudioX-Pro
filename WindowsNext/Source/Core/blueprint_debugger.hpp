#pragma once

// Shared Core node-level Blueprint debugger. C++20, header-only.

#include <algorithm>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <limits>
#include <mutex>
#include <span>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace mtb::blueprint {

using GraphId = std::uint64_t;
using NodeId = std::uint64_t;
using ExecutionSequence = std::uint64_t;

static_assert(
    std::unsigned_integral<GraphId> &&
    std::unsigned_integral<NodeId> &&
    std::unsigned_integral<ExecutionSequence>);

enum class DebugRunMode : std::uint8_t {
    Running,
    Paused,
    SteppingNode,
    StepNode = SteppingNode,
    SteppingGraph,
    StepGraph = SteppingGraph,
    Stopped
};

using DebuggerMode = DebugRunMode;
using DebuggerRunMode = DebugRunMode;

[[nodiscard]] constexpr std::string_view debug_run_mode_name(
    const DebugRunMode mode) noexcept
{
    switch (mode) {
    case DebugRunMode::Running:
        return "Running";
    case DebugRunMode::Paused:
        return "Paused";
    case DebugRunMode::SteppingNode:
        return "SteppingNode";
    case DebugRunMode::SteppingGraph:
        return "SteppingGraph";
    case DebugRunMode::Stopped:
        return "Stopped";
    }
    return "Unknown";
}

enum class DebugEventKind : std::uint8_t {
    NodeStarted,
    NodeEntered = NodeStarted,
    NodeFinished,
    NodeCompleted = NodeFinished,
    NodeExited = NodeFinished,
    NodeFailed,
    BreakpointHit,
    BreakpointReached = BreakpointHit,
    Paused,
    GraphPaused = Paused,
    NodePaused = Paused,
    Resumed,
    GraphResumed = Resumed,
    StepNodeRequested,
    StepNode = StepNodeRequested,
    StepGraphRequested,
    StepGraph = StepGraphRequested,
    Stopped,
    GraphStopped = Stopped
};

using DebuggerEventKind = DebugEventKind;

[[nodiscard]] constexpr std::string_view debug_event_kind_name(
    const DebugEventKind kind) noexcept
{
    switch (kind) {
    case DebugEventKind::NodeStarted:
        return "NodeStarted";
    case DebugEventKind::NodeFinished:
        return "NodeFinished";
    case DebugEventKind::NodeFailed:
        return "NodeFailed";
    case DebugEventKind::BreakpointHit:
        return "BreakpointHit";
    case DebugEventKind::Paused:
        return "Paused";
    case DebugEventKind::Resumed:
        return "Resumed";
    case DebugEventKind::StepNodeRequested:
        return "StepNodeRequested";
    case DebugEventKind::StepGraphRequested:
        return "StepGraphRequested";
    case DebugEventKind::Stopped:
        return "Stopped";
    }
    return "Unknown";
}

struct Breakpoint {
    GraphId graph_id = 0;
    NodeId node_id = 0;
    bool operator==(const Breakpoint&) const noexcept = default;
};

struct DebugEvent {
    ExecutionSequence sequence = 0;
    std::uint64_t timestamp_ns = 0;
    std::uint64_t thread_tag = 0;
    GraphId graph_id = 0;
    NodeId node_id = 0;
    DebugEventKind kind = DebugEventKind::NodeStarted;
    bool has_error = false;
};

using DebuggerEvent = DebugEvent;

struct DebugSnapshot {
    DebugRunMode mode = DebugRunMode::Running;
    GraphId graph_id = 0;
    NodeId current_node = 0;
    std::size_t breakpoint_count = 0;
    std::size_t retained_events = 0;
    std::size_t dropped_events = 0;
    ExecutionSequence last_sequence = 0;
    bool pause_all_nodes = false;
};

using DebuggerState = DebugSnapshot;
using DebuggerSnapshot = DebugSnapshot;

class BlueprintDebugger final {
public:
    explicit BlueprintDebugger(
        const std::size_t max_events = 256U) noexcept
        : max_events_(max_events == 0U ? 1U : max_events)
    {
    }

    bool add_breakpoint(
        const GraphId graph,
        const NodeId node)
    {
        if (graph == 0U || node == 0U) {
            return false;
        }
        std::scoped_lock lock(mutex_);
        return breakpoints_.emplace(BreakpointKey{graph, node}).second;
    }

    bool remove_breakpoint(
        const GraphId graph,
        const NodeId node)
    {
        if (graph == 0U || node == 0U) {
            return false;
        }
        std::scoped_lock lock(mutex_);
        const bool removed =
            breakpoints_.erase(BreakpointKey{graph, node}) > 0U;
        if (removed) {
            if (const auto it = graph_states_.find(graph);
                it != graph_states_.end())
            {
                if (it->second.suppressed_breakpoint_node == node) {
                    it->second.suppressed_breakpoint_node = 0U;
                }
                if (it->second.current_node == node) {
                    it->second.paused_on_breakpoint = false;
                }
            }
        }
        return removed;
    }

    void clear_breakpoints(const GraphId graph = 0U)
    {
        std::scoped_lock lock(mutex_);
        if (graph == 0U) {
            breakpoints_.clear();
            for (auto& [gid, state] : graph_states_) {
                (void)gid;
                state.paused_on_breakpoint = false;
                state.suppressed_breakpoint_node = 0U;
            }
            return;
        }
        for (auto it = breakpoints_.begin(); it != breakpoints_.end();) {
            if (it->graph == graph) {
                it = breakpoints_.erase(it);
            } else {
                ++it;
            }
        }
        if (const auto it = graph_states_.find(graph);
            it != graph_states_.end())
        {
            it->second.paused_on_breakpoint = false;
            it->second.suppressed_breakpoint_node = 0U;
        }
    }

    [[nodiscard]] bool has_breakpoint(
        const GraphId graph,
        const NodeId node) const
    {
        if (graph == 0U || node == 0U) {
            return false;
        }
        std::scoped_lock lock(mutex_);
        return breakpoints_.contains(BreakpointKey{graph, node});
    }

    [[nodiscard]] std::size_t breakpoint_count() const
    {
        std::scoped_lock lock(mutex_);
        return breakpoints_.size();
    }

    [[nodiscard]] std::vector<Breakpoint> breakpoints(
        const GraphId graph = 0U) const
    {
        std::scoped_lock lock(mutex_);
        std::vector<Breakpoint> result;
        result.reserve(breakpoints_.size());
        for (const auto& bp : breakpoints_) {
            if (graph == 0U || bp.graph == graph) {
                result.push_back(Breakpoint{bp.graph, bp.node});
            }
        }
        return result;
    }

    [[nodiscard]] bool should_break_before(
        const GraphId graph,
        const NodeId node) const
    {
        if (graph == 0U || node == 0U) {
            return false;
        }
        std::scoped_lock lock(mutex_);
        if (global_paused_) {
            return true;
        }
        if (const auto it = graph_states_.find(graph);
            it != graph_states_.end())
        {
            const GraphState& state = it->second;
            if (state.mode == DebugRunMode::Paused ||
                state.mode == DebugRunMode::Stopped ||
                state.pause_all_nodes)
            {
                return true;
            }
            if (state.mode == DebugRunMode::SteppingNode ||
                state.mode == DebugRunMode::SteppingGraph)
            {
                return false;
            }
            if (state.suppressed_breakpoint_node == node) {
                return false;
            }
        }
        return breakpoints_.contains(BreakpointKey{graph, node});
    }

    void pause()
    {
        std::scoped_lock lock(mutex_);
        if (active_graph_ != 0U) {
            GraphState& state = touch_graph_locked(active_graph_);
            state.mode = DebugRunMode::Paused;
            state.pause_all_nodes = true;
            state.paused_on_breakpoint = false;
            state.suppressed_breakpoint_node = 0U;
            append_locked(
                DebugEventKind::Paused,
                active_graph_,
                state.current_node,
                0U,
                0U);
        } else {
            global_paused_ = true;
            append_locked(DebugEventKind::Paused, 0U, 0U, 0U, 0U);
        }
    }

    void pause(
        const GraphId graph,
        const NodeId node = 0U,
        const std::uint64_t timestamp_ns = 0U,
        const std::uint64_t thread_tag = 0U)
    {
        if (graph == 0U) {
            return;
        }
        std::scoped_lock lock(mutex_);
        GraphState& state = touch_graph_locked(graph);
        if (node != 0U) {
            state.current_node = node;
        }
        state.mode = DebugRunMode::Paused;
        state.pause_all_nodes = true;
        state.paused_on_breakpoint = node != 0U &&
            breakpoints_.contains(BreakpointKey{graph, node});
        state.suppressed_breakpoint_node = 0U;
        append_locked(
            DebugEventKind::Paused,
            graph,
            state.current_node,
            timestamp_ns,
            thread_tag);
    }

    void stop()
    {
        std::scoped_lock lock(mutex_);
        if (active_graph_ != 0U) {
            GraphState& state = touch_graph_locked(active_graph_);
            state.mode = DebugRunMode::Stopped;
            state.pause_all_nodes = true;
            state.paused_on_breakpoint = false;
            state.suppressed_breakpoint_node = 0U;
            append_locked(
                DebugEventKind::Stopped,
                active_graph_,
                state.current_node,
                0U,
                0U);
        } else {
            global_paused_ = true;
            append_locked(DebugEventKind::Stopped, 0U, 0U, 0U, 0U);
        }
    }

    void stop(
        const GraphId graph,
        const std::uint64_t timestamp_ns = 0U,
        const std::uint64_t thread_tag = 0U)
    {
        if (graph == 0U) {
            return;
        }
        std::scoped_lock lock(mutex_);
        GraphState& state = touch_graph_locked(graph);
        state.mode = DebugRunMode::Stopped;
        state.pause_all_nodes = true;
        state.paused_on_breakpoint = false;
        state.suppressed_breakpoint_node = 0U;
        append_locked(
            DebugEventKind::Stopped,
            graph,
            state.current_node,
            timestamp_ns,
            thread_tag);
    }

    void step_node()
    {
        std::scoped_lock lock(mutex_);
        global_paused_ = false;
        if (active_graph_ != 0U) {
            apply_step_node_locked(active_graph_, 0U, 0U);
        }
    }

    void step_node(
        const GraphId graph,
        const std::uint64_t timestamp_ns = 0U,
        const std::uint64_t thread_tag = 0U)
    {
        if (graph == 0U) {
            return;
        }
        std::scoped_lock lock(mutex_);
        global_paused_ = false;
        apply_step_node_locked(graph, timestamp_ns, thread_tag);
    }

    void step_graph()
    {
        std::scoped_lock lock(mutex_);
        global_paused_ = false;
        if (active_graph_ != 0U) {
            apply_step_graph_locked(active_graph_, 0U, 0U);
        }
    }

    void step_graph(
        const GraphId graph,
        const std::uint64_t timestamp_ns = 0U,
        const std::uint64_t thread_tag = 0U)
    {
        if (graph == 0U) {
            return;
        }
        std::scoped_lock lock(mutex_);
        global_paused_ = false;
        apply_step_graph_locked(graph, timestamp_ns, thread_tag);
    }

    void mark_resumed()
    {
        std::scoped_lock lock(mutex_);
        global_paused_ = false;
        if (active_graph_ != 0U) {
            apply_resume_locked(active_graph_, 0U, 0U);
        }
    }

    void mark_resumed(
        const GraphId graph,
        const std::uint64_t timestamp_ns = 0U,
        const std::uint64_t thread_tag = 0U)
    {
        if (graph == 0U) {
            return;
        }
        std::scoped_lock lock(mutex_);
        global_paused_ = false;
        apply_resume_locked(graph, timestamp_ns, thread_tag);
    }

    void resume()
    {
        mark_resumed();
    }

    void resume(
        const GraphId graph,
        const std::uint64_t timestamp_ns = 0U,
        const std::uint64_t thread_tag = 0U)
    {
        mark_resumed(graph, timestamp_ns, thread_tag);
    }

    void on_node_started(
        const GraphId graph,
        const NodeId node,
        const std::uint64_t timestamp_ns = 0U,
        const std::uint64_t thread_tag = 0U)
    {
        if (graph == 0U || node == 0U) {
            return;
        }
        std::scoped_lock lock(mutex_);
        GraphState& state = touch_graph_locked(graph);
        state.current_node = node;

        const bool suppressed_once =
            state.suppressed_breakpoint_node == node &&
            state.mode != DebugRunMode::Paused &&
            state.mode != DebugRunMode::Stopped;
        state.suppressed_breakpoint_node = 0U;

        const bool hit_breakpoint =
            !suppressed_once &&
            breakpoints_.contains(BreakpointKey{graph, node});
        if (hit_breakpoint) {
            state.mode = DebugRunMode::Paused;
            state.pause_all_nodes = true;
            state.paused_on_breakpoint = true;
        } else {
            state.paused_on_breakpoint = false;
        }

        append_locked(
            DebugEventKind::NodeStarted,
            graph,
            node,
            timestamp_ns,
            thread_tag);

        if (hit_breakpoint) {
            append_locked(
                DebugEventKind::BreakpointHit,
                graph,
                node,
                timestamp_ns,
                thread_tag);
        }
    }

    void on_node_finished(
        const GraphId graph,
        const NodeId node,
        const bool failed = false,
        const std::uint64_t timestamp_ns = 0U,
        const std::uint64_t thread_tag = 0U)
    {
        if (graph == 0U || node == 0U) {
            return;
        }
        std::scoped_lock lock(mutex_);
        GraphState& state = touch_graph_locked(graph);
        state.current_node = node;

        const DebugEventKind finish_kind = failed
            ? DebugEventKind::NodeFailed
            : DebugEventKind::NodeFinished;

        append_locked(
            finish_kind,
            graph,
            node,
            timestamp_ns,
            thread_tag,
            failed);

        if (state.mode == DebugRunMode::SteppingNode) {
            state.mode = DebugRunMode::Paused;
            state.pause_all_nodes = true;
            state.paused_on_breakpoint = false;
            append_locked(
                DebugEventKind::Paused,
                graph,
                node,
                timestamp_ns,
                thread_tag);
        }
    }

    void on_graph_finished(
        const GraphId graph,
        const std::uint64_t timestamp_ns = 0U,
        const std::uint64_t thread_tag = 0U)
    {
        if (graph == 0U) {
            return;
        }
        std::scoped_lock lock(mutex_);
        GraphState& state = touch_graph_locked(graph);
        if (state.mode == DebugRunMode::SteppingGraph) {
            state.mode = DebugRunMode::Paused;
            state.pause_all_nodes = true;
            state.paused_on_breakpoint = false;
            append_locked(
                DebugEventKind::Paused,
                graph,
                state.current_node,
                timestamp_ns,
                thread_tag);
        }
    }

    void on_graph_tick_finished(
        const GraphId graph,
        const std::uint64_t timestamp_ns = 0U,
        const std::uint64_t thread_tag = 0U)
    {
        on_graph_finished(graph, timestamp_ns, thread_tag);
    }

    [[nodiscard]] DebugSnapshot snapshot() const
    {
        std::scoped_lock lock(mutex_);
        return snapshot_locked(active_graph_);
    }

    [[nodiscard]] DebugSnapshot snapshot(const GraphId graph) const
    {
        std::scoped_lock lock(mutex_);
        return snapshot_locked(graph);
    }

    [[nodiscard]] DebugSnapshot snapshot_for(const GraphId graph) const
    {
        std::scoped_lock lock(mutex_);
        return snapshot_locked(graph);
    }

    [[nodiscard]] bool is_paused(const GraphId graph = 0U) const
    {
        std::scoped_lock lock(mutex_);
        if (global_paused_) {
            return true;
        }
        const GraphId target = graph != 0U ? graph : active_graph_;
        if (target == 0U) {
            return false;
        }
        if (const auto it = graph_states_.find(target);
            it != graph_states_.end())
        {
            return it->second.mode == DebugRunMode::Paused ||
                it->second.pause_all_nodes;
        }
        return false;
    }

    [[nodiscard]] bool is_stopped(const GraphId graph = 0U) const
    {
        std::scoped_lock lock(mutex_);
        const GraphId target = graph != 0U ? graph : active_graph_;
        if (target == 0U) {
            return false;
        }
        if (const auto it = graph_states_.find(target);
            it != graph_states_.end())
        {
            return it->second.mode == DebugRunMode::Stopped;
        }
        return false;
    }

    bool clear_graph_state(const GraphId graph)
    {
        if (graph == 0U) {
            return false;
        }
        std::scoped_lock lock(mutex_);
        const bool erased = graph_states_.erase(graph) > 0U;
        if (active_graph_ == graph) {
            active_graph_ = graph_states_.empty()
                ? 0U
                : graph_states_.begin()->first;
        }
        return erased;
    }

    void clear_events()
    {
        std::scoped_lock lock(mutex_);
        events_.clear();
        dropped_events_ = 0U;
    }

    void reset()
    {
        std::scoped_lock lock(mutex_);
        breakpoints_.clear();
        graph_states_.clear();
        events_.clear();
        active_graph_ = 0U;
        next_sequence_ = 0U;
        dropped_events_ = 0U;
        global_paused_ = false;
    }

    std::size_t copy_events(const std::span<DebugEvent> out) const
    {
        std::scoped_lock lock(mutex_);
        const std::size_t count = (std::min)(out.size(), events_.size());
        const std::size_t offset = events_.size() - count;
        for (std::size_t i = 0; i < count; ++i) {
            out[i] = events_[offset + i];
        }
        return count;
    }

    [[nodiscard]] std::vector<DebugEvent> events(
        const std::size_t limit = 0U) const
    {
        std::scoped_lock lock(mutex_);
        std::vector<DebugEvent> result(events_.begin(), events_.end());
        if (limit != 0U && result.size() > limit) {
            const std::size_t skip = result.size() - limit;
            result.erase(
                result.begin(),
                result.begin() + static_cast<std::ptrdiff_t>(skip));
        }
        return result;
    }

    [[nodiscard]] std::vector<DebugEvent> events_for(
        const GraphId graph) const
    {
        std::scoped_lock lock(mutex_);
        std::vector<DebugEvent> result;
        for (const auto& ev : events_) {
            if (graph == 0U || ev.graph_id == graph) {
                result.push_back(ev);
            }
        }
        return result;
    }

    [[nodiscard]] std::vector<DebugEvent> events_since(
        const ExecutionSequence after_sequence,
        const GraphId graph = 0U) const
    {
        std::scoped_lock lock(mutex_);
        std::vector<DebugEvent> result;
        for (const auto& ev : events_) {
            if (ev.sequence > after_sequence &&
                (graph == 0U || ev.graph_id == graph))
            {
                result.push_back(ev);
            }
        }
        return result;
    }

    [[nodiscard]] std::size_t max_events() const noexcept
    {
        return max_events_;
    }

private:
    struct BreakpointKey {
        GraphId graph = 0;
        NodeId node = 0;
        bool operator==(const BreakpointKey&) const noexcept = default;
    };

    struct BreakpointHash {
        [[nodiscard]] std::size_t operator()(
            const BreakpointKey& key) const noexcept
        {
            const std::uint64_t h1 = key.graph * 0x9E3779B97F4A7C15ULL;
            const std::uint64_t h2 = key.node * 0xBF58476D1CE4E5B9ULL;
            std::uint64_t mixed = h1 ^ (h2 + 0x9E3779B97F4A7C15ULL +
                (h1 << 6U) + (h1 >> 2U));
            mixed ^= (mixed >> 30U);
            mixed *= 0xBF58476D1CE4E5B9ULL;
            mixed ^= (mixed >> 27U);
            return static_cast<std::size_t>(mixed);
        }
    };

    struct GraphState {
        DebugRunMode mode = DebugRunMode::Running;
        NodeId current_node = 0;
        NodeId suppressed_breakpoint_node = 0;
        bool pause_all_nodes = false;
        bool paused_on_breakpoint = false;
    };

    GraphState& touch_graph_locked(const GraphId graph)
    {
        active_graph_ = graph;
        return graph_states_[graph];
    }

    void suppress_current_breakpoint_locked(
        const GraphId graph,
        GraphState& state)
    {
        if (state.paused_on_breakpoint ||
            (state.current_node != 0U &&
             breakpoints_.contains(BreakpointKey{graph, state.current_node})))
        {
            state.suppressed_breakpoint_node = state.current_node;
        }
        state.paused_on_breakpoint = false;
    }

    void apply_step_node_locked(
        const GraphId graph,
        const std::uint64_t timestamp_ns,
        const std::uint64_t thread_tag)
    {
        GraphState& state = touch_graph_locked(graph);
        suppress_current_breakpoint_locked(graph, state);
        state.mode = DebugRunMode::SteppingNode;
        state.pause_all_nodes = false;
        append_locked(
            DebugEventKind::StepNodeRequested,
            graph,
            state.current_node,
            timestamp_ns,
            thread_tag);
    }

    void apply_step_graph_locked(
        const GraphId graph,
        const std::uint64_t timestamp_ns,
        const std::uint64_t thread_tag)
    {
        GraphState& state = touch_graph_locked(graph);
        suppress_current_breakpoint_locked(graph, state);
        state.mode = DebugRunMode::SteppingGraph;
        state.pause_all_nodes = false;
        append_locked(
            DebugEventKind::StepGraphRequested,
            graph,
            state.current_node,
            timestamp_ns,
            thread_tag);
    }

    void apply_resume_locked(
        const GraphId graph,
        const std::uint64_t timestamp_ns,
        const std::uint64_t thread_tag)
    {
        GraphState& state = touch_graph_locked(graph);
        suppress_current_breakpoint_locked(graph, state);
        state.mode = DebugRunMode::Running;
        state.pause_all_nodes = false;
        append_locked(
            DebugEventKind::Resumed,
            graph,
            state.current_node,
            timestamp_ns,
            thread_tag);
    }

    void append_locked(
        const DebugEventKind kind,
        const GraphId graph,
        const NodeId node,
        const std::uint64_t timestamp_ns,
        const std::uint64_t thread_tag,
        const bool has_error = false)
    {
        const ExecutionSequence next_seq = next_sequence_ ==
            (std::numeric_limits<ExecutionSequence>::max)()
            ? (std::numeric_limits<ExecutionSequence>::max)()
            : next_sequence_ + 1U;

        const DebugEvent event{
            next_seq,
            timestamp_ns,
            thread_tag,
            graph,
            node,
            kind,
            has_error
        };

        // Push first for strong exception safety before mutating sequence/drop counters.
        events_.push_back(event);
        next_sequence_ = next_seq;

        if (events_.size() > max_events_) {
            events_.pop_front();
            if (dropped_events_ !=
                (std::numeric_limits<std::size_t>::max)())
            {
                ++dropped_events_;
            }
        }
    }

    [[nodiscard]] DebugSnapshot snapshot_locked(const GraphId graph) const
    {
        DebugSnapshot snap;
        snap.graph_id = graph;
        snap.breakpoint_count = breakpoints_.size();
        snap.retained_events = events_.size();
        snap.dropped_events = dropped_events_;
        snap.last_sequence = next_sequence_;
        if (global_paused_) {
            snap.mode = DebugRunMode::Paused;
            snap.pause_all_nodes = true;
        }

        if (graph != 0U) {
            if (const auto it = graph_states_.find(graph);
                it != graph_states_.end())
            {
                snap.mode = it->second.mode;
                snap.current_node = it->second.current_node;
                snap.pause_all_nodes = it->second.pause_all_nodes;
            }
        }
        return snap;
    }

    const std::size_t max_events_;
    mutable std::mutex mutex_;
    std::unordered_set<BreakpointKey, BreakpointHash> breakpoints_;
    std::unordered_map<GraphId, GraphState> graph_states_;
    std::deque<DebugEvent> events_;
    GraphId active_graph_ = 0;
    ExecutionSequence next_sequence_ = 0;
    std::size_t dropped_events_ = 0;
    bool global_paused_ = false;
};

} // namespace mtb::blueprint