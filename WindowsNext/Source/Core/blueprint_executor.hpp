#pragma once
// Blueprint Studio Stage 1 interpreted executor (C++20, header-only).
//
// Runs validated GraphDocuments with node behaviour supplied by a
// NodeRegistry. Execution flows along Execution pins; data inputs are pulled
// from the connected output: a pure node (no Execution pins) is evaluated on
// demand, an impure node's last written output is read as stored.
//
// Debugging and profiling go through BlueprintExecutionHooks: every executed
// node (pure ones too, nested inside their caller) runs inside a NodeScope,
// so the debugger trace and profiler see real execution. Breakpoints are the
// debugger's. Run state (running, paused, stepping, stopped, faulted) is kept
// per graph here and mirrored into BlueprintDebugger's per-graph mode, which
// snapshot(graph) reports (see docs/BLUEPRINT_EXECUTION.md).
//
// Threading: tick() runs on one thread per executor. pause/resume/step/stop/
// cancel may be called from any thread; they take effect before the next
// node is dispatched. Node functions must not call tick() re-entrantly.
#include "blueprint_execution_hooks.hpp"
#include "blueprint_graph_document.hpp"

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <unordered_set>
#include <string>
#include <unordered_map>
#include <utility>
#include <optional>
#include <variant>
#include <vector>

namespace mtb::blueprint {

struct Vec3 {
    double x = 0, y = 0, z = 0;
    friend bool operator==(const Vec3&, const Vec3&) = default;
};
// Asset references are carried as their id string.
using Value = std::variant<std::monostate, bool, std::int64_t, double, std::string, Vec3>;

enum class NodeStatus : std::uint8_t { Ok, Failed };
enum class GraphRunState : std::uint8_t { Idle, Running, Paused, StepNode, StepGraph, Stopped, Faulted };
enum class TickResult : std::uint8_t {
    Idle,       // nothing was pending
    Completed,  // all pending work ran; the tick boundary was reached
    Paused,     // stopped before a node (pause, breakpoint or end of a step)
    Stopped,    // stop() or cancel(): pending work discarded
    Faulted     // a node failed or a limit was hit; see error()
};

[[nodiscard]] constexpr const char* run_state_name(GraphRunState s) noexcept
{
    switch (s) {
    case GraphRunState::Idle: return "idle";
    case GraphRunState::Running: return "running";
    case GraphRunState::Paused: return "paused";
    case GraphRunState::StepNode: return "step node";
    case GraphRunState::StepGraph: return "step graph";
    case GraphRunState::Stopped: return "stopped";
    case GraphRunState::Faulted: return "faulted";
    }
    return "unknown";
}

struct ExecutionLimits {
    std::size_t max_nodes_per_tick = 100000U;  // guards runaway exec loops
    std::size_t max_pure_depth = 256U;         // guards data cycles / deep chains
    std::size_t max_pending = 100000U;         // guards fan-out explosions
};

// One node waiting to run, with the execution output that queued it (for the
// editor's run stack). `from` is 0 for a node queued by trigger() (an event).
struct PendingWork {
    NodeId node = 0;
    NodeId from = 0;
    PinId via = 0;
};

struct ExecutionError {
    NodeId node = 0U;
    std::string message;
};

class GraphExecutor;

// Breakpoints and stepping hold execution before a node with Execution pins.
// A pure node (data only) runs inside the node that reads it and can never be
// held, so an editor should not offer a breakpoint on it.
[[nodiscard]] inline bool can_hold_breakpoint(const GraphNode& node) noexcept
{
    for (const auto& p : node.pins)
        if (p.type == PinType::Execution) return true;
    return false;
}
[[nodiscard]] inline bool can_hold_breakpoint(const GraphDocument& doc, NodeId node) noexcept
{
    const auto* n = detail::find_node(doc, node);
    return n != nullptr && can_hold_breakpoint(*n);
}

// What a node function sees while it runs.
class NodeContext {
public:
    [[nodiscard]] GraphId graph() const noexcept { return graph_; }
    [[nodiscard]] NodeId node() const noexcept { return node_; }
    // Value of a data input: the connected source, or `fallback` when the pin
    // is unconnected or the source has produced nothing yet.
    [[nodiscard]] Value input(PinId pin, Value fallback = {});
    template <class T>
    [[nodiscard]] T input_as(PinId pin, T fallback)
    {
        const Value v = input(pin);
        if (const T* p = std::get_if<T>(&v)) return *p;
        return fallback;
    }
    void set_output(PinId pin, Value value);
    // Continue along an Execution output. Several fire() calls run in call
    // order, each branch to completion before the next (sequence semantics).
    void fire(PinId exec_output) { fired_.push_back(exec_output); }
    // Fail this node with a message; equivalent to returning Failed.
    void fail(std::string message) { failed_ = true; message_ = std::move(message); }

private:
    friend class GraphExecutor;
    NodeContext(GraphExecutor& owner, void* runtime, GraphId g, NodeId n, std::size_t depth)
        : owner_(owner), runtime_(runtime), graph_(g), node_(n), depth_(depth) {}
    GraphExecutor& owner_;
    void* runtime_;   // GraphExecutor::Runtime of this graph
    GraphId graph_;
    NodeId node_;
    std::size_t depth_;
    std::vector<PinId> fired_;
    bool failed_ = false;
    std::string message_;
};

using NodeFunction = std::function<NodeStatus(NodeContext&)>;
struct NodeDefinition {
    std::string name;
    NodeFunction run;
};

class NodeRegistry {
public:
    bool add(std::uint32_t type_id, NodeDefinition definition)
    {
        if (type_id == 0U || !definition.run) return false;
        return types_.emplace(type_id, std::move(definition)).second;
    }
    [[nodiscard]] const NodeDefinition* find(std::uint32_t type_id) const
    {
        const auto it = types_.find(type_id);
        return it == types_.end() ? nullptr : &it->second;
    }
private:
    std::unordered_map<std::uint32_t, NodeDefinition> types_;
};

// Why load() refused a graph (beyond validate_graph's diagnostics).
enum class LoadProblem : std::uint8_t {
    None, InvalidGraph, DuplicateGraph, UnknownNodeType, MultipleDataSources, RequiredInputUnconnected
};
struct LoadResult {
    LoadProblem problem = LoadProblem::None;
    NodeId node = 0U;
    PinId pin = 0U;
    GraphValidationResult validation;
    [[nodiscard]] bool ok() const noexcept { return problem == LoadProblem::None; }
};

class GraphExecutor {
public:
    GraphExecutor(const NodeRegistry& registry, BlueprintExecutionHooks& hooks, ExecutionLimits limits = {})
        : registry_(registry), hooks_(hooks), limits_(limits) {}
    GraphExecutor(const GraphExecutor&) = delete;
    GraphExecutor& operator=(const GraphExecutor&) = delete;

    // Validates and indexes a graph. Several graphs may be loaded at once.
    LoadResult load(const GraphDocument& doc)
    {
        LoadResult r;
        r.validation = validate_graph(doc);
        if (!r.validation.valid()) { r.problem = LoadProblem::InvalidGraph; return r; }
        if (graphs_.count(doc.id)) { r.problem = LoadProblem::DuplicateGraph; return r; }
        auto g = std::make_unique<Runtime>();
        g->doc = doc;
        for (const auto& n : g->doc.nodes) {
            if (!registry_.find(n.type_id)) { r.problem = LoadProblem::UnknownNodeType; r.node = n.id; return r; }
            g->nodes.emplace(n.id, &n);
        }
        for (const auto& c : g->doc.connections) {
            const auto* pin = detail::find_pin(*g->nodes.at(c.from.node_id), c.from.pin_id);
            if (pin->type == PinType::Execution) {
                g->exec_targets[key(c.from.node_id, c.from.pin_id)].push_back(c.to.node_id);
            } else if (!g->data_source.emplace(key(c.to.node_id, c.to.pin_id), c.from).second) {
                r.problem = LoadProblem::MultipleDataSources; r.node = c.to.node_id; r.pin = c.to.pin_id; return r;
            }
        }
        for (const auto& n : g->doc.nodes) {
            bool exec = false;
            for (const auto& p : n.pins) {
                if (p.type == PinType::Execution) exec = true;
                else if (p.direction == PinDirection::Input && p.required && !g->data_source.count(key(n.id, p.id))) {
                    r.problem = LoadProblem::RequiredInputUnconnected; r.node = n.id; r.pin = p.id; return r;
                }
            }
            if (!exec) g->pure.insert(n.id);
        }
        std::lock_guard lock(mutex_);
        graphs_.emplace(doc.id, std::move(g));
        // A graph reloaded under the same id must not inherit the old run's
        // Paused mode: the debugger would then not record breakpoint hits.
        hooks_.debugger().resume(doc.id);
        return r;
    }
    bool unload(GraphId graph) { std::lock_guard lock(mutex_); return graphs_.erase(graph) != 0U; }
    [[nodiscard]] bool loaded(GraphId graph) const { std::lock_guard lock(mutex_); return graphs_.count(graph) != 0U; }

    // Queues an entry node (an event). It runs on the next tick. Starting a
    // stopped or faulted graph clears its state.
    bool trigger(GraphId graph, NodeId entry)
    {
        std::lock_guard lock(mutex_);
        auto* g = find(graph);
        if (!g || !g->nodes.count(entry) || g->pure.count(entry)) return false;
        if (g->state == GraphRunState::Stopped || g->state == GraphRunState::Faulted) {
            g->state = GraphRunState::Idle; g->error = {}; g->outputs.clear(); g->clear_path();
            hooks_.debugger().resume(graph);   // leave the stop (or a faulted step) behind here too
        }
        if (g->pending.size() >= limits_.max_pending) return false;
        g->pending.insert(g->pending.begin(), PendingWork{entry, 0, 0});  // after anything queued
        return true;
    }

    // Runs pending work for one graph until it is drained (tick boundary),
    // paused, stopped or faulted.
    TickResult tick(GraphId graph)
    {
        Runtime* g = nullptr;
        { std::lock_guard lock(mutex_); g = find(graph); }
        if (!g) return TickResult::Idle;
        std::size_t dispatched = 0;
        bool any = false;
        for (;;) {
            NodeId node = 0;
            {
                std::lock_guard lock(mutex_);
                if (g->cancel.exchange(false)) { discard(*g, GraphRunState::Stopped); hooks_.stop(graph); return TickResult::Stopped; }
                if (g->state == GraphRunState::Stopped || g->state == GraphRunState::Faulted)
                    return g->state == GraphRunState::Stopped ? TickResult::Stopped : TickResult::Faulted;
                if (g->pending.empty()) break;
                if (g->state == GraphRunState::Paused) {
                    // Record the node actually held (pause may have arrived
                    // while the previous node was still running).
                    g->paused_at = g->pending.back().node;
                    if (!g->resume_past) g->resume_past = g->paused_at;
                    return TickResult::Paused;
                }
                node = g->pending.back().node;
                // A breakpoint stops before the node; continuing from it runs
                // the node once without stopping on it again.
                if (g->resume_past != node && hooks_.debugger().has_breakpoint(graph, node)) {
                    (void)hooks_.debugger().should_break_before(graph, node);  // records BreakpointReached
                    g->state = GraphRunState::Paused; g->paused_at = node; g->resume_past = node;
                    return TickResult::Paused;
                }
                if (g->state == GraphRunState::Idle) g->state = GraphRunState::Running;
                g->resume_past = 0; g->paused_at = 0;
                g->pending.pop_back();
                g->note_ran(node);
            }
            if (++dispatched > limits_.max_nodes_per_tick) {
                return fault(*g, node, "more than " + std::to_string(limits_.max_nodes_per_tick) + " nodes in one tick (possible endless loop)");
            }
            any = true;
            std::vector<PinId> fired;
            ExecutionError failure;
            if (!dispatch(*g, node, 0, fired, failure)) return TickResult::Faulted;
            std::lock_guard lock(mutex_);
            // Push in reverse so the first fired branch runs first and fully.
            for (auto pin = fired.rbegin(); pin != fired.rend(); ++pin) {
                const auto it = g->exec_targets.find(key(node, *pin));
                if (it == g->exec_targets.end()) continue;
                for (auto t = it->second.rbegin(); t != it->second.rend(); ++t) {
                    if (g->pending.size() >= limits_.max_pending) {
                        g->state = GraphRunState::Faulted; g->error = {node, "too many pending nodes"}; g->pending.clear();
                        return TickResult::Faulted;
                    }
                    g->pending.push_back(PendingWork{*t, node, *pin});
                }
            }
            if (g->state == GraphRunState::StepNode) {   // one node, then hold
                g->state = GraphRunState::Paused;
                g->paused_at = g->pending.empty() ? 0 : g->pending.back().node;
                g->resume_past = g->paused_at;   // already held here: a breakpoint on it must not hold it again
                if (!g->pending.empty()) return TickResult::Paused;
            }
        }
        std::lock_guard lock(mutex_);
        if (!any) return TickResult::Idle;
        hooks_.graph_tick_finished(graph);
        g->clear_path();   // tick boundary: nothing is under way any more
        if (g->state == GraphRunState::StepGraph) g->state = GraphRunState::Paused;   // hold at the next tick
        else if (g->state == GraphRunState::Running) g->state = GraphRunState::Idle;
        return TickResult::Completed;
    }

    // Controls (any thread). They mirror into the debugger's event trace.
    void pause(GraphId graph) { control(graph, [&](Runtime& g) {
        if (g.state == GraphRunState::Stopped || g.state == GraphRunState::Faulted) return;
        g.state = GraphRunState::Paused; g.paused_at = g.pending.empty() ? 0 : g.pending.back().node;
        g.resume_past = g.paused_at;
        hooks_.pause(graph, g.paused_at); }); }
    void resume(GraphId graph) { control(graph, [&](Runtime& g) {
        if (g.state != GraphRunState::Paused) return;
        g.state = g.pending.empty() ? GraphRunState::Idle : GraphRunState::Running; hooks_.resume(graph); }); }
    // Runs exactly one node, then pauses before the next.
    void step_node(GraphId graph) { control(graph, [&](Runtime& g) {
        if (g.state != GraphRunState::Paused) return;
        g.state = GraphRunState::StepNode; hooks_.step_node(graph); }); }
    // Runs the rest of the current tick, then pauses at the next tick.
    void step_graph(GraphId graph) { control(graph, [&](Runtime& g) {
        if (g.state != GraphRunState::Paused) return;
        g.state = GraphRunState::StepGraph; hooks_.step_graph(graph); }); }
    // Discards pending work; outputs are kept for inspection.
    void stop(GraphId graph) { control(graph, [&](Runtime& g) {
        discard(g, GraphRunState::Stopped); hooks_.stop(graph); }); }
    // Thread-safe request honoured before the next node (also from inside a node).
    void cancel(GraphId graph) { std::lock_guard lock(mutex_); if (auto* g = find(graph)) g->cancel = true; }

    [[nodiscard]] GraphRunState state(GraphId graph) const { std::lock_guard lock(mutex_); const auto* g = find(graph); return g ? g->state : GraphRunState::Idle; }
    // The node execution is held before (0 when none).
    [[nodiscard]] NodeId paused_at(GraphId graph) const { std::lock_guard lock(mutex_); const auto* g = find(graph); return g ? g->paused_at : 0; }
    [[nodiscard]] std::size_t pending(GraphId graph) const { std::lock_guard lock(mutex_); const auto* g = find(graph); return g ? g->pending.size() : 0; }
    [[nodiscard]] ExecutionError error(GraphId graph) const { std::lock_guard lock(mutex_); const auto* g = find(graph); return g ? g->error : ExecutionError{}; }
    // For the run stack: nodes waiting to run, the next one first (when held,
    // the first is the node held before). Empty for an unknown graph.
    [[nodiscard]] std::vector<PendingWork> run_queue(GraphId graph) const
    {
        std::lock_guard lock(mutex_);
        const auto* g = find(graph);
        if (!g) return {};
        return {g->pending.rbegin(), g->pending.rend()};
    }
    // Execution nodes run since the last tick boundary, oldest first: at most
    // the last `max_path` of them, `path_dropped` counting earlier ones. Kept
    // through a pause and a fault (it shows how execution got there); cleared
    // when a tick completes, by stop() and by a restart after stop or fault.
    static constexpr std::size_t max_path = 32;
    [[nodiscard]] std::vector<NodeId> recent_path(GraphId graph) const
    {
        std::lock_guard lock(mutex_);
        const auto* g = find(graph);
        if (!g) return {};
        std::vector<NodeId> out;
        out.reserve(g->path.size());
        for (std::size_t i = 0; i < g->path.size(); ++i) out.push_back(g->path[(g->path_start + i) % g->path.size()]);
        return out;
    }
    [[nodiscard]] std::uint64_t path_dropped(GraphId graph) const
    {
        std::lock_guard lock(mutex_);
        const auto* g = find(graph);
        return g ? g->path_dropped : 0;
    }
    // Last value an impure node wrote to an output pin.
    [[nodiscard]] Value output(GraphId graph, NodeId node, PinId pin) const
    {
        std::lock_guard lock(mutex_);
        const auto* g = find(graph);
        if (!g) return {};
        const auto it = g->outputs.find(key(node, pin));
        return it == g->outputs.end() ? Value{} : it->second;
    }
    // For the watch panel: the last value written to an output pin by any
    // node, pure nodes included (their last evaluation). nullopt when the pin
    // has not been written since load().
    [[nodiscard]] std::optional<Value> last_value(GraphId graph, NodeId node, PinId pin) const
    {
        std::lock_guard lock(mutex_);
        const auto* g = find(graph);
        if (!g) return std::nullopt;
        if (const auto it = g->outputs.find(key(node, pin)); it != g->outputs.end()) return it->second;
        if (const auto it = g->pure_last.find(key(node, pin)); it != g->pure_last.end()) return it->second;
        return std::nullopt;
    }

private:
    friend class NodeContext;
    using Key = std::pair<NodeId, PinId>;
    static Key key(NodeId n, PinId p) noexcept { return {n, p}; }

    struct Runtime {
        GraphDocument doc;
        std::unordered_map<NodeId, const GraphNode*> nodes;
        std::map<Key, std::vector<NodeId>> exec_targets;   // exec output -> targets, connection order
        std::map<Key, GraphEndpoint> data_source;          // data input -> connected output
        std::unordered_set<NodeId> pure;                    // nodes with no Execution pins
        std::map<Key, Value> outputs;                       // impure node outputs
        std::vector<PendingWork> pending;                   // stack: back() runs next
        std::vector<NodeId> path;                           // ring of the last max_path nodes run
        std::size_t path_start = 0;
        std::uint64_t path_dropped = 0;
        void note_ran(NodeId n)
        {
            if (path.size() < max_path) { path.push_back(n); return; }
            path[path_start] = n; path_start = (path_start + 1) % max_path; ++path_dropped;
        }
        void clear_path() noexcept { path.clear(); path_start = 0; path_dropped = 0; }
        GraphRunState state = GraphRunState::Idle;
        NodeId paused_at = 0, resume_past = 0;
        ExecutionError error;
        std::atomic<bool> cancel{false};
        // Per-dispatch scratch for pure nodes.
        std::map<Key, Value> pure_values;
        std::map<Key, Value> pure_last;                     // last pure output, kept for inspection
        std::vector<NodeId> evaluating;
    };

    Runtime* find(GraphId id) { const auto it = graphs_.find(id); return it == graphs_.end() ? nullptr : it->second.get(); }
    const Runtime* find(GraphId id) const { const auto it = graphs_.find(id); return it == graphs_.end() ? nullptr : it->second.get(); }

    template <class F>
    void control(GraphId graph, F&& f) { std::lock_guard lock(mutex_); if (auto* g = find(graph)) f(*g); }

    static void discard(Runtime& g, GraphRunState to)
    {
        g.pending.clear(); g.paused_at = 0; g.resume_past = 0; g.state = to;
        if (to == GraphRunState::Stopped) g.clear_path();
    }
    TickResult fault(Runtime& g, NodeId node, std::string message)
    {
        std::lock_guard lock(mutex_);
        g.pending.clear(); g.paused_at = 0; g.resume_past = 0;
        g.state = GraphRunState::Faulted; g.error = {node, std::move(message)};
        return TickResult::Faulted;
    }

    // A pure node read by another node failed. Carries the innermost failure
    // up through the readers; a reader that catches it and carries on leaves
    // no trace behind (error() is written only when the graph faults).
    struct PureNodeFailure : std::runtime_error {
        explicit PureNodeFailure(ExecutionError e) : std::runtime_error(e.message), error(std::move(e)) {}
        ExecutionError error;
    };

    // Runs one node inside a NodeScope. Exec nodes start at depth 0; pure
    // nodes run nested inside the node that reads them. Returns false when the
    // node failed; `failure` then names the innermost failing node.
    bool dispatch(Runtime& g, NodeId node, std::size_t depth, std::vector<PinId>& fired, ExecutionError& failure)
    {
        const auto* def = registry_.find(g.nodes.at(node)->type_id);
        if (depth == 0) { g.pure_values.clear(); g.evaluating.clear(); }
        NodeContext ctx(*this, &g, g.doc.id, node, depth);
        failure = {};
        {
            auto scope = hooks_.begin_node(g.doc.id, node);
            try {
                const NodeStatus status = def->run(ctx);
                if (status == NodeStatus::Failed || ctx.failed_) {
                    scope.mark_failed();
                    failure = {node, ctx.message_.empty() ? def->name + " failed" : ctx.message_};
                }
            } catch (const PureNodeFailure& inner) {
                // A failing pure node fails its reader; report the innermost node.
                scope.mark_failed();
                failure = inner.error;
            } catch (const std::exception& e) {
                scope.mark_failed();
                failure = {node, def->name + ": " + e.what()};
            } catch (...) {
                scope.mark_failed();
                failure = {node, def->name + ": unknown exception"};
            }
        }
        if (!failure.message.empty()) {
            if (depth == 0) fault(g, failure.node, failure.message);
            return false;
        }
        fired = std::move(ctx.fired_);
        return true;
    }

    Value read_input(Runtime& g, NodeId node, PinId pin, std::size_t depth, Value fallback)
    {
        const auto src = g.data_source.find(key(node, pin));
        if (src == g.data_source.end()) return fallback;
        const NodeId from = src->second.node_id;
        const Key out = key(from, src->second.pin_id);
        if (!g.pure.count(from)) {
            std::lock_guard lock(mutex_);
            const auto it = g.outputs.find(out);
            return it == g.outputs.end() ? fallback : it->second;
        }
        if (const auto it = g.pure_values.find(out); it != g.pure_values.end()) return it->second;
        for (const NodeId e : g.evaluating)
            if (e == from) throw std::runtime_error("data cycle through node " + std::to_string(from));
        if (depth + 1 > limits_.max_pure_depth) throw std::runtime_error("data chain deeper than " + std::to_string(limits_.max_pure_depth));
        g.evaluating.push_back(from);
        std::vector<PinId> ignored;
        ExecutionError failure;
        const bool ok = dispatch(g, from, depth + 1, ignored, failure);
        g.evaluating.pop_back();
        if (!ok) throw PureNodeFailure(std::move(failure));
        const auto it = g.pure_values.find(out);
        return it == g.pure_values.end() ? fallback : it->second;
    }
    void write_output(Runtime& g, NodeId node, PinId pin, Value v)
    {
        std::lock_guard lock(mutex_);
        if (g.pure.count(node)) { g.pure_last[key(node, pin)] = v; g.pure_values[key(node, pin)] = std::move(v); return; }
        g.outputs[key(node, pin)] = std::move(v);
    }

    const NodeRegistry& registry_;
    BlueprintExecutionHooks& hooks_;
    ExecutionLimits limits_;
    mutable std::mutex mutex_;
    std::unordered_map<GraphId, std::unique_ptr<Runtime>> graphs_;
};

inline Value NodeContext::input(PinId pin, Value fallback)
{
    return owner_.read_input(*static_cast<GraphExecutor::Runtime*>(runtime_), node_, pin, depth_, std::move(fallback));
}
inline void NodeContext::set_output(PinId pin, Value value)
{
    owner_.write_output(*static_cast<GraphExecutor::Runtime*>(runtime_), node_, pin, std::move(value));
}

} // namespace mtb::blueprint
