// Blueprint Stage 1 executor: real dispatch through BlueprintExecutionHooks.
#include "../Source/Core/blueprint_executor.hpp"
#include <atomic>
#include <cassert>
#include <chrono>
#include <cstdio>
#include <string>
#include <thread>
#include <vector>

using namespace mtb::blueprint;

namespace {
// Node types used by the tests.
enum : std::uint32_t { Event = 1, Log, Add, Const, Branch, Sequence, Fail, Throw, Loop, Counter, Cancel, True, Wait };

std::vector<std::string> log_lines;
std::atomic<bool> wait_started{false}, wait_release{false};
GraphExecutor* active = nullptr;

GraphPin exec_in(PinId id) { return {id, PinDirection::Input, PinType::Execution, false}; }
GraphPin exec_out(PinId id) { return {id, PinDirection::Output, PinType::Execution, false}; }
GraphPin data_in(PinId id, PinType t, bool required = false) { return {id, PinDirection::Input, t, required}; }
GraphPin data_out(PinId id, PinType t) { return {id, PinDirection::Output, t, false}; }

// Pin layout per type (exec in 1 / exec out 2 unless noted).
GraphNode node(NodeId id, std::uint32_t type)
{
    switch (type) {
    case Event: return {id, type, {exec_out(2)}};
    case Log: return {id, type, {exec_in(1), exec_out(2), data_in(3, PinType::Any)}};
    case Add: return {id, type, {data_in(1, PinType::Integer, true), data_in(2, PinType::Integer, true), data_out(3, PinType::Integer)}};
    case Const: return {id, type, {data_out(1, PinType::Integer)}};
    case True: return {id, type, {data_out(1, PinType::Boolean)}};
    case Branch: return {id, type, {exec_in(1), data_in(2, PinType::Boolean), exec_out(3), exec_out(4)}};
    case Sequence: return {id, type, {exec_in(1), exec_out(2), exec_out(3)}};
    case Counter: return {id, type, {exec_in(1), exec_out(2), data_out(3, PinType::Integer)}};
    default: return {id, type, {exec_in(1), exec_out(2)}};
    }
}
GraphConnection wire(NodeId a, PinId ap, NodeId b, PinId bp) { return {{a, ap}, {b, bp}}; }

NodeRegistry registry()
{
    NodeRegistry r;
    auto add = [&r](std::uint32_t t, const char* name, NodeFunction f) { const bool ok = r.add(t, {name, std::move(f)}); assert(ok); };
    add(Event, "Event", [](NodeContext& c) { c.fire(2); return NodeStatus::Ok; });
    add(Log, "Log", [](NodeContext& c) {
        const Value v = c.input(3);
        std::string text = std::to_string(c.node());
        if (const auto* i = std::get_if<std::int64_t>(&v)) text += "=" + std::to_string(*i);
        log_lines.push_back(text);
        c.fire(2);
        return NodeStatus::Ok;
    });
    add(Add, "Add", [](NodeContext& c) {
        // Read in a fixed order (operands of + have no defined order).
        const std::int64_t a = c.input_as<std::int64_t>(1, 0);
        const std::int64_t b = c.input_as<std::int64_t>(2, 0);
        c.set_output(3, a + b);
        return NodeStatus::Ok;
    });
    add(Const, "Const", [](NodeContext& c) { c.set_output(1, std::int64_t(c.node() * 10)); return NodeStatus::Ok; });
    add(True, "True", [](NodeContext& c) { c.set_output(1, true); return NodeStatus::Ok; });
    add(Branch, "Branch", [](NodeContext& c) { c.fire(c.input_as<bool>(2, false) ? 3 : 4); return NodeStatus::Ok; });
    add(Sequence, "Sequence", [](NodeContext& c) { c.fire(2); c.fire(3); return NodeStatus::Ok; });
    add(Fail, "Fail", [](NodeContext& c) { c.fail("deliberate failure"); return NodeStatus::Ok; });
    add(Throw, "Throw", [](NodeContext&) -> NodeStatus { throw std::runtime_error("boom"); });
    add(Loop, "Loop", [](NodeContext& c) { c.fire(2); return NodeStatus::Ok; });
    add(Counter, "Counter", [](NodeContext& c) {
        static std::int64_t n = 0;
        c.set_output(3, ++n);
        c.fire(2);
        return NodeStatus::Ok;
    });
    add(Cancel, "Cancel", [](NodeContext& c) { active->cancel(c.graph()); c.fire(2); return NodeStatus::Ok; });
    add(Wait, "Wait", [](NodeContext& c) {
        wait_started = true;
        while (!wait_release) std::this_thread::sleep_for(std::chrono::milliseconds(1));
        c.fire(2);
        return NodeStatus::Ok;
    });
    return r;
}

// Event 1 -> Sequence 2 -> [Branch 3 (cond: True 4) -> true: Log 5 / false: Log 6] then Log 7
GraphDocument branching(GraphId id)
{
    GraphDocument g;
    g.id = id;
    g.nodes = {node(1, Event), node(2, Sequence), node(3, Branch), node(4, True), node(5, Log), node(6, Log), node(7, Log)};
    g.connections = {wire(1, 2, 2, 1), wire(2, 2, 3, 1), wire(4, 1, 3, 2), wire(3, 3, 5, 1), wire(3, 4, 6, 1), wire(2, 3, 7, 1)};
    return g;
}

std::vector<DebugEventKind> kinds_for(const BlueprintDebugger& d, GraphId g, NodeId n)
{
    std::vector<DebugEventKind> out;
    for (const auto& e : d.events_for(g)) if (e.node_id == n) out.push_back(e.kind);
    return out;
}
} // namespace

int main()
{
    const NodeRegistry types = registry();

    // 1. Load checks.
    {
        BlueprintExecutionHooks hooks;
        GraphExecutor ex(types, hooks);
        GraphDocument unknown; unknown.id = 1; unknown.nodes = {{1, 999, {exec_out(2)}}};
        auto r = ex.load(unknown);
        assert(r.problem == LoadProblem::UnknownNodeType && r.node == 1);
        GraphDocument twice; twice.id = 2;
        twice.nodes = {node(1, Const), node(2, Const), node(3, Event), node(4, Log)};
        twice.connections = {wire(3, 2, 4, 1), wire(1, 1, 4, 3), wire(2, 1, 4, 3)};
        r = ex.load(twice);
        assert(r.problem == LoadProblem::MultipleDataSources && r.node == 4 && r.pin == 3);
        GraphDocument missing; missing.id = 3; missing.nodes = {node(1, Add)};
        assert(ex.load(missing).problem == LoadProblem::RequiredInputUnconnected);
        GraphDocument bad = branching(4); bad.connections.push_back(wire(1, 2, 99, 1));
        assert(ex.load(bad).problem == LoadProblem::InvalidGraph);
        assert(ex.load(branching(5)).ok());
        assert(ex.load(branching(5)).problem == LoadProblem::DuplicateGraph);
        assert(!ex.trigger(5, 4));                       // pure nodes are not entry points
        assert(ex.tick(5) == TickResult::Idle);           // nothing queued
    }

    // 2. Data flow and nested scopes: Event 1 -> Log 2 reading Add 3 (Const 4 + Const 5).
    {
        log_lines.clear();
        BlueprintExecutionHooks hooks;
        GraphExecutor ex(types, hooks);
        GraphDocument g; g.id = 10;
        g.nodes = {node(1, Event), node(2, Log), node(3, Add), node(4, Const), node(5, Const)};
        g.connections = {wire(1, 2, 2, 1), wire(3, 3, 2, 3), wire(4, 1, 3, 1), wire(5, 1, 3, 2)};
        assert(ex.load(g).ok());
        assert(ex.trigger(10, 1));
        assert(ex.tick(10) == TickResult::Completed);
        assert(log_lines == std::vector<std::string>{"2=90"});
        // Pure nodes run nested inside the node that reads them.
        std::vector<std::pair<NodeId, DebugEventKind>> trace;
        for (const auto& e : hooks.debugger().events_for(10)) trace.emplace_back(e.node_id, e.kind);
        const std::vector<std::pair<NodeId, DebugEventKind>> expected{
            {1, DebugEventKind::NodeStarted}, {1, DebugEventKind::NodeCompleted},
            {2, DebugEventKind::NodeStarted},
            {3, DebugEventKind::NodeStarted},
            {4, DebugEventKind::NodeStarted}, {4, DebugEventKind::NodeCompleted},
            {5, DebugEventKind::NodeStarted}, {5, DebugEventKind::NodeCompleted},
            {3, DebugEventKind::NodeCompleted},
            {2, DebugEventKind::NodeCompleted}};
        assert(trace == expected);
        NodeProfile p;
        for (NodeId n = 1; n <= 5; ++n) { assert(hooks.profiler().find(10, n, p) && p.calls == 1 && p.failures == 0); }
        assert(ex.state(10) == GraphRunState::Idle);
    }

    // 3. Sequence runs each branch to completion in order; Branch follows its condition.
    {
        log_lines.clear();
        BlueprintExecutionHooks hooks;
        GraphExecutor ex(types, hooks);
        assert(ex.load(branching(20)).ok());
        assert(ex.trigger(20, 1) && ex.tick(20) == TickResult::Completed);
        assert((log_lines == std::vector<std::string>{"5", "7"}));
    }

    // 4. Breakpoints stop before the node, survive extra ticks, and resume once.
    {
        log_lines.clear();
        BlueprintExecutionHooks hooks;
        GraphExecutor ex(types, hooks);
        assert(ex.load(branching(30)).ok());
        assert(hooks.debugger().add_breakpoint(30, 5));
        assert(ex.trigger(30, 1));
        assert(ex.tick(30) == TickResult::Paused);
        assert(ex.state(30) == GraphRunState::Paused && ex.paused_at(30) == 5 && log_lines.empty());
        assert(kinds_for(hooks.debugger(), 30, 5) == std::vector<DebugEventKind>{DebugEventKind::BreakpointReached});
        assert(ex.tick(30) == TickResult::Paused && log_lines.empty());   // still held
        ex.resume(30);
        assert(ex.tick(30) == TickResult::Completed);                     // no second stop on node 5
        assert((log_lines == std::vector<std::string>{"5", "7"}));
        log_lines.clear();
        assert(ex.trigger(30, 1) && ex.tick(30) == TickResult::Paused && ex.paused_at(30) == 5);  // hits again next run
        hooks.debugger().remove_breakpoint(30, 5);
        ex.resume(30);
        assert(ex.tick(30) == TickResult::Completed && log_lines.size() == 2);
    }

    // 5. Pause, step node, step graph.
    {
        log_lines.clear();
        BlueprintExecutionHooks hooks;
        GraphExecutor ex(types, hooks);
        assert(ex.load(branching(40)).ok());
        assert(ex.trigger(40, 1));
        ex.pause(40);
        assert(ex.tick(40) == TickResult::Paused && ex.paused_at(40) == 1 && hooks.debugger().events_for(40).size() == 1);  // only GraphPaused
        ex.step_node(40);
        assert(ex.tick(40) == TickResult::Paused && ex.paused_at(40) == 2);   // ran Event only
        ex.step_node(40);
        assert(ex.tick(40) == TickResult::Paused && ex.paused_at(40) == 3);   // ran Sequence
        ex.step_node(40);
        assert(ex.tick(40) == TickResult::Paused && ex.paused_at(40) == 5);   // Branch chose true
        assert(log_lines.empty());
        ex.step_graph(40);
        assert(ex.tick(40) == TickResult::Completed && ex.state(40) == GraphRunState::Paused);  // rest of the tick, then hold
        assert((log_lines == std::vector<std::string>{"5", "7"}));
        assert(ex.trigger(40, 1) && ex.tick(40) == TickResult::Paused && log_lines.size() == 2);  // held at the next tick
        ex.resume(40);
        assert(ex.tick(40) == TickResult::Completed && log_lines.size() == 4);
        // Controls do nothing in the wrong state.
        ex.step_node(40);
        assert(ex.state(40) == GraphRunState::Idle);
    }

    // 6. A failing node faults the graph: later nodes do not run, the trace and
    //    profiler record the failure, and a new trigger starts clean.
    {
        log_lines.clear();
        BlueprintExecutionHooks hooks;
        GraphExecutor ex(types, hooks);
        GraphDocument g; g.id = 50;
        g.nodes = {node(1, Event), node(2, Fail), node(3, Log)};
        g.connections = {wire(1, 2, 2, 1), wire(2, 2, 3, 1)};
        assert(ex.load(g).ok());
        assert(ex.trigger(50, 1) && ex.tick(50) == TickResult::Faulted);
        assert(ex.state(50) == GraphRunState::Faulted && ex.error(50).node == 2 && ex.error(50).message == "deliberate failure");
        assert(log_lines.empty() && ex.pending(50) == 0);
        const auto k = kinds_for(hooks.debugger(), 50, 2);
        assert(k.size() == 2 && k[1] == DebugEventKind::NodeFailed);
        NodeProfile p; assert(hooks.profiler().find(50, 2, p) && p.calls == 1 && p.failures == 1);
        assert(ex.tick(50) == TickResult::Faulted);
        assert(ex.trigger(50, 1) && ex.state(50) == GraphRunState::Idle && ex.error(50).message.empty());
        assert(ex.tick(50) == TickResult::Faulted);
        assert(hooks.profiler().find(50, 2, p) && p.calls == 2 && p.failures == 2);
    }

    // 7. Exceptions from a node, and from a pure node read inside another node.
    {
        BlueprintExecutionHooks hooks;
        GraphExecutor ex(types, hooks);
        GraphDocument g; g.id = 60;
        g.nodes = {node(1, Event), node(2, Throw)};
        g.connections = {wire(1, 2, 2, 1)};
        assert(ex.load(g).ok() && ex.trigger(60, 1) && ex.tick(60) == TickResult::Faulted);
        assert(ex.error(60).node == 2 && ex.error(60).message == "Throw: boom");

        NodeRegistry more = registry();
        assert(more.add(100, {"BadPure", [](NodeContext&) -> NodeStatus { throw std::runtime_error("bad value"); }}));
        BlueprintExecutionHooks hooks2;
        GraphExecutor ex2(more, hooks2);
        GraphDocument h; h.id = 61;
        h.nodes = {node(1, Event), node(2, Log), {3, 100, {data_out(1, PinType::Integer)}}};
        h.connections = {wire(1, 2, 2, 1), wire(3, 1, 2, 3)};
        assert(ex2.load(h).ok() && ex2.trigger(61, 1) && ex2.tick(61) == TickResult::Faulted);
        assert(ex2.error(61).node == 3 && ex2.error(61).message == "BadPure: bad value");   // innermost node reported
        NodeProfile p;
        assert(hooks2.profiler().find(61, 3, p) && p.failures == 1);
        assert(hooks2.profiler().find(61, 2, p) && p.failures == 1);                        // and its reader failed too
    }

    // 8. Limits: a data cycle and an endless exec loop fault instead of hanging.
    {
        BlueprintExecutionHooks hooks;
        ExecutionLimits limits; limits.max_nodes_per_tick = 1000;
        GraphExecutor ex(types, hooks, limits);
        GraphDocument cycle; cycle.id = 70;
        cycle.nodes = {node(1, Event), node(2, Log), node(3, Add), node(4, Add), node(5, Const), node(6, Const)};
        cycle.connections = {wire(1, 2, 2, 1), wire(3, 3, 2, 3), wire(4, 3, 3, 1), wire(5, 1, 3, 2), wire(3, 3, 4, 1), wire(6, 1, 4, 2)};
        const auto loaded = ex.load(cycle);
        if (loaded.ok()) {
            assert(ex.trigger(70, 1) && ex.tick(70) == TickResult::Faulted);
            assert(ex.error(70).message.find("data cycle") != std::string::npos);
            std::printf("data cycle: caught at run time (%s)\n", ex.error(70).message.c_str());
        } else {
            assert(loaded.problem == LoadProblem::InvalidGraph);   // acceptable if validation rejects cycles
        }
        GraphDocument loop; loop.id = 71;
        loop.nodes = {node(1, Event), node(2, Loop)};
        loop.connections = {wire(1, 2, 2, 1), wire(2, 2, 2, 1)};
        assert(ex.load(loop).ok() && ex.trigger(71, 1));
        assert(ex.tick(71) == TickResult::Faulted && ex.error(71).message.find("endless loop") != std::string::npos);
        NodeProfile p; assert(hooks.profiler().find(71, 2, p) && p.calls == 999);
    }

    // 9. Several graphs: pausing or breaking one leaves the others running.
    {
        log_lines.clear();
        BlueprintExecutionHooks hooks;
        GraphExecutor ex(types, hooks);
        assert(ex.load(branching(80)).ok() && ex.load(branching(81)).ok() && ex.load(branching(82)).ok());
        assert(hooks.debugger().add_breakpoint(82, 7));
        assert(ex.trigger(80, 1) && ex.trigger(81, 1) && ex.trigger(82, 1));
        ex.pause(80);
        assert(ex.tick(80) == TickResult::Paused);
        assert(ex.tick(81) == TickResult::Completed && log_lines.size() == 2);   // several nodes, not held by graph 80
        assert(ex.tick(82) == TickResult::Paused && ex.paused_at(82) == 7);      // its own breakpoint only
        assert(ex.state(81) == GraphRunState::Idle && ex.state(80) == GraphRunState::Paused);
        assert(ex.trigger(81, 1) && ex.tick(81) == TickResult::Completed && log_lines.size() == 5);
        ex.resume(80); ex.resume(82);
        assert(ex.tick(80) == TickResult::Completed && ex.tick(82) == TickResult::Completed);
        NodeProfile p;
        assert(hooks.profiler().find(81, 1, p) && p.calls == 2);
        assert(hooks.profiler().find(80, 1, p) && p.calls == 1);
        assert(ex.unload(81) && !ex.loaded(81) && ex.tick(81) == TickResult::Idle);
    }

    // 10. Stop and cancel discard pending work; impure outputs persist between ticks.
    {
        log_lines.clear();
        BlueprintExecutionHooks hooks;
        GraphExecutor ex(types, hooks);
        active = &ex;
        GraphDocument g; g.id = 90;
        g.nodes = {node(1, Event), node(2, Cancel), node(3, Log)};
        g.connections = {wire(1, 2, 2, 1), wire(2, 2, 3, 1)};
        assert(ex.load(g).ok() && ex.trigger(90, 1));
        assert(ex.tick(90) == TickResult::Stopped && log_lines.empty() && ex.state(90) == GraphRunState::Stopped);
        assert(kinds_for(hooks.debugger(), 90, 0).back() == DebugEventKind::GraphStopped);

        GraphDocument c; c.id = 91;
        c.nodes = {node(1, Event), node(2, Counter), node(3, Log)};
        c.connections = {wire(1, 2, 2, 1), wire(2, 2, 3, 1), wire(2, 3, 3, 3)};
        assert(ex.load(c).ok());
        assert(ex.trigger(91, 1) && ex.tick(91) == TickResult::Completed);
        assert(ex.trigger(91, 1) && ex.tick(91) == TickResult::Completed);
        assert((log_lines == std::vector<std::string>{"3=1", "3=2"}));
        assert(std::get<std::int64_t>(ex.output(91, 2, 3)) == 2);
        assert(ex.trigger(91, 1));
        ex.stop(91);
        assert(ex.pending(91) == 0 && ex.tick(91) == TickResult::Stopped && log_lines.size() == 2);
        assert(std::get<std::int64_t>(ex.output(91, 2, 3)) == 2);       // kept for inspection
        assert(ex.trigger(91, 1) && ex.tick(91) == TickResult::Completed && log_lines.size() == 3);
    }

    // 11. Pause from another thread takes effect before the next node.
    {
        log_lines.clear();
        BlueprintExecutionHooks hooks;
        GraphExecutor ex(types, hooks);
        GraphDocument g; g.id = 95;
        g.nodes = {node(1, Event), node(2, Wait), node(3, Log)};
        g.connections = {wire(1, 2, 2, 1), wire(2, 2, 3, 1)};
        assert(ex.load(g).ok() && ex.trigger(95, 1));
        TickResult result = TickResult::Idle;
        std::thread worker([&] { result = ex.tick(95); });
        while (!wait_started) std::this_thread::sleep_for(std::chrono::milliseconds(1));
        ex.pause(95);
        wait_release = true;
        worker.join();
        assert(result == TickResult::Paused && ex.paused_at(95) == 3 && log_lines.empty());
        ex.resume(95);
        assert(ex.tick(95) == TickResult::Completed && log_lines.size() == 1);
    }

    // 12. The debugger's per-graph mode follows the executor, so a breakpoint
    //     hit is still traced after stop and run, after a fault and after the
    //     graph is reloaded (Blueprint Studio reloads after every edit).
    {
        BlueprintExecutionHooks hooks;
        GraphExecutor ex(types, hooks);
        auto& dbg = hooks.debugger();
        auto hits = [&](GraphId g, NodeId n) {
            std::size_t count = 0;
            for (const auto k : kinds_for(dbg, g, n)) count += k == DebugEventKind::BreakpointReached;
            return count;
        };
        assert(ex.load(branching(100)).ok() && ex.load(branching(101)).ok());
        assert(dbg.add_breakpoint(100, 5));
        ex.pause(101);
        assert(ex.trigger(100, 1));
        ex.stop(100);
        assert(dbg.snapshot(100).mode == DebugRunMode::Paused);
        assert(ex.trigger(100, 1));
        assert(dbg.snapshot(100).mode == DebugRunMode::Running);
        assert(ex.tick(100) == TickResult::Paused && ex.paused_at(100) == 5 && hits(100, 5) == 1);
        assert(dbg.snapshot(100).mode == DebugRunMode::Paused && dbg.snapshot(100).current_node == 5);

        assert(ex.unload(100) && ex.load(branching(100)).ok());             // reloaded while held
        assert(dbg.snapshot(100).mode == DebugRunMode::Running && dbg.has_breakpoint(100, 5));
        assert(ex.trigger(100, 1) && ex.tick(100) == TickResult::Paused && hits(100, 5) == 2);
        assert(dbg.snapshot(101).mode == DebugRunMode::Paused);              // graph 101 was left alone

        GraphDocument g; g.id = 102;
        g.nodes = {node(1, Event), node(2, Fail)};
        g.connections = {wire(1, 2, 2, 1)};
        assert(ex.load(g).ok() && ex.trigger(102, 1));
        ex.pause(102);
        ex.step_node(102);
        assert(ex.tick(102) == TickResult::Paused && ex.paused_at(102) == 2);
        ex.step_node(102);
        assert(ex.tick(102) == TickResult::Faulted);                         // the debugger is left Paused by the step
        assert(dbg.add_breakpoint(102, 2));
        assert(ex.trigger(102, 1) && ex.tick(102) == TickResult::Paused && hits(102, 2) == 1);
    }

    // 13. Stepping on to a node that has a breakpoint: the next step (or
    //     resume) runs that node instead of stopping on it a second time.
    {
        log_lines.clear();
        BlueprintExecutionHooks hooks;
        GraphExecutor ex(types, hooks);
        assert(ex.load(branching(110)).ok());
        assert(hooks.debugger().add_breakpoint(110, 5) && hooks.debugger().add_breakpoint(110, 7));
        assert(ex.trigger(110, 1));
        ex.pause(110);
        for (int i = 0; i < 3; ++i) { ex.step_node(110); assert(ex.tick(110) == TickResult::Paused); }
        assert(ex.paused_at(110) == 5 && log_lines.empty());
        ex.step_node(110);
        assert(ex.tick(110) == TickResult::Paused && ex.paused_at(110) == 7);
        assert(log_lines == std::vector<std::string>{"5"});
        ex.resume(110);
        assert(ex.tick(110) == TickResult::Completed);
        assert((log_lines == std::vector<std::string>{"5", "7"}));
        // A later run still stops on both.
        assert(ex.trigger(110, 1) && ex.tick(110) == TickResult::Paused && ex.paused_at(110) == 5);
        ex.resume(110);
        assert(ex.tick(110) == TickResult::Paused && ex.paused_at(110) == 7);
    }

    std::printf("blueprint_executor_test: all checks passed\n");
    return 0;
}
