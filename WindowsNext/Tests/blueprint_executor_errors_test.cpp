// Blueprint executor: which node a failure is blamed on, and where a
// breakpoint can hold execution.
//
// A failing pure (data-only) node used to write the graph's error at once,
// before its reader decided anything. A reader that caught the failure and
// carried on left that error behind: error() reported a fault on a healthy,
// idle graph, and a later real failure in the same graph was blamed on the
// old pure node. Breakpoints on pure nodes are never hit (they run inside
// their reader), so the editor must not offer them.
#include "../Source/Core/blueprint_executor.hpp"
#include <cassert>
#include <cstdio>
#include <stdexcept>
#include <string>

using namespace mtb::blueprint;

namespace {
enum : std::uint32_t { Event = 1, Tolerant, BadPure, Fail, Forward, Log };

GraphPin exec_in(PinId id) { return {id, PinDirection::Input, PinType::Execution, false}; }
GraphPin exec_out(PinId id) { return {id, PinDirection::Output, PinType::Execution, false}; }
GraphPin data_in(PinId id) { return {id, PinDirection::Input, PinType::Any, false}; }
GraphPin data_out(PinId id) { return {id, PinDirection::Output, PinType::Integer, false}; }
GraphConnection wire(NodeId a, PinId ap, NodeId b, PinId bp) { return {{a, ap}, {b, bp}}; }

GraphNode node(NodeId id, std::uint32_t type)
{
    switch (type) {
    case Event: return {id, type, {exec_out(2)}};
    case Tolerant: case Log: return {id, type, {exec_in(1), exec_out(2), data_in(3)}};
    case BadPure: return {id, type, {data_out(1)}};
    case Forward: return {id, type, {data_in(1), data_out(2)}};   // pure, passes its input on
    default: return {id, type, {exec_in(1), exec_out(2)}};
    }
}

int tolerant_runs = 0;

NodeRegistry registry()
{
    NodeRegistry r;
    auto add = [&r](std::uint32_t t, const char* name, NodeFunction f) { const bool ok = r.add(t, {name, std::move(f)}); assert(ok); (void)ok; };
    add(Event, "Event", [](NodeContext& c) { c.fire(2); return NodeStatus::Ok; });
    // Reads its input but copes with a failing source (uses a default).
    add(Tolerant, "Tolerant", [](NodeContext& c) {
        ++tolerant_runs;
        std::int64_t v = -1;
        try { v = c.input_as<std::int64_t>(3, 0); } catch (const std::exception&) {}
        c.set_output(3, v);
        c.fire(2);
        return NodeStatus::Ok;
    });
    add(Log, "Log", [](NodeContext& c) { (void)c.input(3); c.fire(2); return NodeStatus::Ok; });
    add(BadPure, "BadPure", [](NodeContext&) -> NodeStatus { throw std::runtime_error("bad value"); });
    add(Forward, "Forward", [](NodeContext& c) { c.set_output(2, c.input(1)); return NodeStatus::Ok; });
    add(Fail, "Fail", [](NodeContext& c) { c.fail("real failure"); return NodeStatus::Ok; });
    return r;
}
} // namespace

int main()
{
    const NodeRegistry types = registry();

    // 1. A reader that copes with a failing pure input leaves no error behind.
    //    Event 1 -> Tolerant 2 (reads BadPure 3).
    {
        BlueprintExecutionHooks hooks;
        GraphExecutor ex(types, hooks);
        GraphDocument g; g.id = 1;
        g.nodes = {node(1, Event), node(2, Tolerant), node(3, BadPure)};
        g.connections = {wire(1, 2, 2, 1), wire(3, 1, 2, 3)};
        assert(ex.load(g).ok());
        tolerant_runs = 0;
        assert(ex.trigger(1, 1) && ex.tick(1) == TickResult::Completed);
        assert(tolerant_runs == 1);
        assert(ex.state(1) == GraphRunState::Idle);
        assert(ex.error(1).node == 0 && ex.error(1).message.empty());   // was node 3, "BadPure: bad value"
        assert(std::get<std::int64_t>(ex.output(1, 2, 3)) == -1);
        // The pure node's own failure is still visible to the profiler.
        NodeProfile p;
        assert(hooks.profiler().find(1, 3, p) && p.failures == 1);
        assert(hooks.profiler().find(1, 2, p) && p.failures == 0);
        // Running again is still clean.
        assert(ex.trigger(1, 1) && ex.tick(1) == TickResult::Completed);
        assert(ex.error(1).message.empty() && tolerant_runs == 2);
    }

    // 2. A later real failure is blamed on the node that failed, not on the
    //    pure node an earlier reader coped with.
    //    Event 1 -> Tolerant 2 (reads BadPure 3) -> Fail 4.
    {
        BlueprintExecutionHooks hooks;
        GraphExecutor ex(types, hooks);
        GraphDocument g; g.id = 2;
        g.nodes = {node(1, Event), node(2, Tolerant), node(3, BadPure), node(4, Fail)};
        g.connections = {wire(1, 2, 2, 1), wire(3, 1, 2, 3), wire(2, 2, 4, 1)};
        assert(ex.load(g).ok());
        assert(ex.trigger(2, 1) && ex.tick(2) == TickResult::Faulted);
        assert(ex.error(2).node == 4);                         // was 3
        assert(ex.error(2).message == "real failure");         // was "BadPure: bad value"
    }

    // 3. Uncaught, the innermost failing node is still named, through a chain
    //    of pure nodes: Event 1 -> Log 2 reads Forward 3 reads Forward 4 reads BadPure 5.
    {
        BlueprintExecutionHooks hooks;
        GraphExecutor ex(types, hooks);
        GraphDocument g; g.id = 3;
        g.nodes = {node(1, Event), node(2, Log), node(3, Forward), node(4, Forward), node(5, BadPure)};
        g.connections = {wire(1, 2, 2, 1), wire(3, 2, 2, 3), wire(4, 2, 3, 1), wire(5, 1, 4, 1)};
        assert(ex.load(g).ok());
        assert(ex.trigger(3, 1) && ex.tick(3) == TickResult::Faulted);
        assert(ex.error(3).node == 5 && ex.error(3).message == "BadPure: bad value");
        NodeProfile p;
        for (NodeId n : {2, 3, 4, 5}) assert(hooks.profiler().find(3, n, p) && p.failures == 1);   // every reader failed too
        // Restarting clears the fault; the same failure comes back the same way.
        assert(ex.trigger(3, 1) && ex.error(3).message.empty());
        assert(ex.tick(3) == TickResult::Faulted && ex.error(3).node == 5);
    }

    // 4. A pure node failing inside a reader that then fails for its own
    //    reason: the reader's own failure is reported (it ran on).
    {
        NodeRegistry more = registry();
        assert(more.add(100, {"CopeThenFail", [](NodeContext& c) {
            try { (void)c.input(3); } catch (const std::exception&) {}
            c.fail("own reason");
            return NodeStatus::Ok;
        }}));
        BlueprintExecutionHooks hooks;
        GraphExecutor ex(more, hooks);
        GraphDocument g; g.id = 4;
        g.nodes = {node(1, Event), {2, 100, {exec_in(1), exec_out(2), data_in(3)}}, node(3, BadPure)};
        g.connections = {wire(1, 2, 2, 1), wire(3, 1, 2, 3)};
        assert(ex.load(g).ok());
        assert(ex.trigger(4, 1) && ex.tick(4) == TickResult::Faulted);
        assert(ex.error(4).node == 2 && ex.error(4).message == "own reason");
    }

    // 5. Where a breakpoint can hold execution.
    {
        GraphDocument g; g.id = 5;
        g.nodes = {node(1, Event), node(2, Log), node(3, Forward), node(4, BadPure), node(5, Fail)};
        g.connections = {wire(1, 2, 2, 1), wire(3, 2, 2, 3), wire(4, 1, 3, 1), wire(2, 2, 5, 1)};
        assert(can_hold_breakpoint(g, 1));   // event: execution out only
        assert(can_hold_breakpoint(g, 2));
        assert(can_hold_breakpoint(g, 5));
        assert(!can_hold_breakpoint(g, 3));  // pure
        assert(!can_hold_breakpoint(g, 4));  // pure
        assert(!can_hold_breakpoint(g, 99)); // missing
        assert(!can_hold_breakpoint(GraphNode{7, Forward, {}}));   // no pins at all

        // The executor agrees: a debugger breakpoint on a pure node never holds,
        // one on an execution node does.
        NodeRegistry more = registry();
        assert(more.add(200, {"Value", [](NodeContext& c) { c.set_output(1, std::int64_t{7}); return NodeStatus::Ok; }}));
        BlueprintExecutionHooks hooks;
        GraphExecutor ex(more, hooks);
        GraphDocument h; h.id = 6;
        h.nodes = {node(1, Event), node(2, Log), node(3, Forward), {4, 200, {data_out(1)}}, node(5, Log)};
        h.connections = {wire(1, 2, 2, 1), wire(3, 2, 2, 3), wire(4, 1, 3, 1), wire(2, 2, 5, 1)};
        assert(ex.load(h).ok());
        assert(!can_hold_breakpoint(h, 3) && !can_hold_breakpoint(h, 4) && can_hold_breakpoint(h, 5));
        hooks.debugger().add_breakpoint(6, 3);
        hooks.debugger().add_breakpoint(6, 4);
        assert(ex.trigger(6, 1) && ex.tick(6) == TickResult::Completed);
        hooks.debugger().add_breakpoint(6, 5);
        assert(ex.trigger(6, 1) && ex.tick(6) == TickResult::Paused && ex.paused_at(6) == 5);
        ex.resume(6);
        assert(ex.tick(6) == TickResult::Completed && ex.error(6).message.empty());
    }

    std::puts("blueprint_executor_errors_test passed");
    return 0;
}
