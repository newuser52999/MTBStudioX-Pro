// Blueprint Studio run stack: the held node, what runs next and what queued
// it, and the nodes already run in this tick (Source/Core/blueprint_run_stack.hpp
// and GraphExecutor::run_queue / recent_path).
#include "../Source/Core/blueprint_run_stack.hpp"

#include <cstdio>
#include <cstdlib>
#include <random>
#include <string>
#include <vector>

using namespace mtb::blueprint;

namespace {
int failures = 0;
void check(bool ok, const char* what)
{
    if (!ok) { std::fprintf(stderr, "FAILED: %s\n", what); ++failures; }
}

enum : std::uint32_t { Event = 1, Seq, Step, Fail, Loop };

GraphPin exec_in(PinId id) { return {id, PinDirection::Input, PinType::Execution, false}; }
GraphPin exec_out(PinId id) { return {id, PinDirection::Output, PinType::Execution, false}; }
GraphConnection wire(NodeId a, PinId ap, NodeId b, PinId bp) { return {{a, ap}, {b, bp}}; }

GraphNode node(NodeId id, std::uint32_t type)
{
    switch (type) {
    case Event: return {id, type, {exec_out(2)}};
    case Seq: return {id, type, {exec_in(1), exec_out(2), exec_out(3)}};   // fires 2 then 3
    default: return {id, type, {exec_in(1), exec_out(2)}};
    }
}

int loop_left = 0;
NodeRegistry registry()
{
    NodeRegistry r;
    r.add(Event, {"Event", [](NodeContext& c) { c.fire(2); return NodeStatus::Ok; }});
    r.add(Seq, {"Sequence", [](NodeContext& c) { c.fire(2); c.fire(3); return NodeStatus::Ok; }});
    r.add(Step, {"Step", [](NodeContext& c) { c.fire(2); return NodeStatus::Ok; }});
    r.add(Fail, {"Fail", [](NodeContext& c) { c.fail("boom"); return NodeStatus::Ok; }});
    r.add(Loop, {"Loop", [](NodeContext& c) { if (loop_left-- > 0) c.fire(2); return NodeStatus::Ok; }});
    return r;
}

std::string name_of(NodeId n)
{
    switch (n) {
    case 1: return "On Start";
    case 2: return "Sequence";
    case 3: return "Print";
    default: return {};
    }
}

std::vector<std::string> lines(const RunStackView& v)
{
    std::vector<std::string> out;
    for (const auto& r : v.rows) out.push_back(describe_run_row(r, name_of));
    return out;
}
} // namespace

int main()
{
    const NodeRegistry types = registry();

    // 1. Unknown graph and an idle graph: nothing to show.
    {
        BlueprintExecutionHooks hooks;
        GraphExecutor ex(types, hooks);
        check(ex.run_queue(9).empty() && ex.recent_path(9).empty() && ex.path_dropped(9) == 0, "unknown graph has no run stack");
        check(build_run_stack(snapshot_run_stack(ex, 9)).empty(), "unknown graph builds an empty view");
    }

    // 2. Event 1 -> Sequence 2 -> (pin 2) Step 3, (pin 3) Step 4. Breakpoint on 3.
    {
        BlueprintExecutionHooks hooks;
        GraphExecutor ex(types, hooks);
        GraphDocument g; g.id = 1;
        g.nodes = {node(1, Event), node(2, Seq), node(3, Step), node(4, Step)};
        g.connections = {wire(1, 2, 2, 1), wire(2, 2, 3, 1), wire(2, 3, 4, 1)};
        check(ex.load(g).ok(), "graph 1 loads");
        check(ex.trigger(1, 1), "trigger");
        auto q = ex.run_queue(1);
        check(q.size() == 1 && q[0].node == 1 && q[0].from == 0, "queued event has no origin");
        auto v = build_run_stack(snapshot_run_stack(ex, 1));
        check(lines(v) == std::vector<std::string>{"Next #1 On Start (event)"}, "idle queue shows Next");

        hooks.debugger().add_breakpoint(1, 3);
        check(ex.tick(1) == TickResult::Paused && ex.paused_at(1) == 3, "held at breakpoint 3");
        q = ex.run_queue(1);
        check(q.size() == 2 && q[0].node == 3 && q[0].from == 2 && q[0].via == 2 && q[1].node == 4 && q[1].from == 2 && q[1].via == 3,
              "queue next first with origins");
        const auto path = ex.recent_path(1);
        check(path == std::vector<NodeId>{1, 2}, "path holds the nodes run so far");
        v = build_run_stack(snapshot_run_stack(ex, 1));
        const std::vector<std::string> want{
            "Held before #3 Print (after #2 Sequence, exec pin 2)",
            "Then #4 (after #2 Sequence, exec pin 3)",
            "Ran #2 Sequence",
            "Ran #1 On Start",
        };
        check(lines(v) == want, "held view text");
        for (const auto& l : lines(v)) std::printf("  %s\n", l.c_str());

        // Step node: 3 runs, held before 4.
        ex.step_node(1);
        check(ex.tick(1) == TickResult::Paused && ex.paused_at(1) == 4, "step holds before 4");
        v = build_run_stack(snapshot_run_stack(ex, 1));
        check(v.rows.size() == 4 && v.rows[0].kind == RunRowKind::Held && v.rows[0].node == 4 && v.rows[1].kind == RunRowKind::Ran && v.rows[1].node == 3,
              "after a step: held 4, newest ran first");

        // Resume to the end of the tick: the stack empties.
        ex.resume(1);
        check(ex.tick(1) == TickResult::Completed, "tick completes");
        check(ex.run_queue(1).empty() && ex.recent_path(1).empty(), "a finished tick leaves nothing");
        check(build_run_stack(snapshot_run_stack(ex, 1)).empty(), "finished view empty");

        // Stop while held clears both.
        check(ex.trigger(1, 1) && ex.tick(1) == TickResult::Paused, "held again");
        ex.stop(1);
        check(ex.run_queue(1).empty() && ex.recent_path(1).empty(), "stop clears queue and path");
        check(build_run_stack(snapshot_run_stack(ex, 1)).empty(), "stopped view empty");
    }

    // 3. A fault keeps the path and names the node; a restart clears it.
    {
        BlueprintExecutionHooks hooks;
        GraphExecutor ex(types, hooks);
        GraphDocument g; g.id = 2;
        g.nodes = {node(1, Event), node(2, Step), node(5, Fail), node(6, Step)};
        g.connections = {wire(1, 2, 2, 1), wire(2, 2, 5, 1), wire(5, 2, 6, 1)};
        check(ex.load(g).ok(), "graph 2 loads");
        check(ex.trigger(2, 1) && ex.tick(2) == TickResult::Faulted, "faults");
        check(ex.recent_path(2) == std::vector<NodeId>{1, 2, 5}, "path kept after a fault");
        const auto v = build_run_stack(snapshot_run_stack(ex, 2));
        check(!v.empty() && v.rows[0].kind == RunRowKind::Faulted && v.rows[0].node == 5, "faulted row first");
        check(v.rows.size() == 4 && v.rows[1].node == 5 && v.rows[3].node == 1, "then the path newest first");
        hooks.debugger().add_breakpoint(2, 2);
        check(ex.trigger(2, 1), "restart after fault");
        check(ex.recent_path(2).empty(), "restart clears the old path");
        check(ex.tick(2) == TickResult::Paused && ex.recent_path(2) == std::vector<NodeId>{1}, "new path starts fresh");
    }

    // 4. A long chain: the path keeps the last max_path nodes and counts the rest.
    {
        BlueprintExecutionHooks hooks;
        GraphExecutor ex(types, hooks);
        GraphDocument g; g.id = 3;
        g.nodes = {node(1, Event), node(2, Loop), node(3, Step)};
        // Loop 2 -> Step 3 -> Loop 2 ... until loop_left runs out; break on Step 3 at the end.
        g.connections = {wire(1, 2, 2, 1), wire(2, 2, 3, 1), wire(3, 2, 2, 1)};
        check(ex.load(g).ok(), "graph 3 loads");
        loop_left = 40;
        check(ex.trigger(3, 1), "trigger loop");
        check(ex.tick(3) == TickResult::Completed && ex.recent_path(3).empty(), "loop completes, path cleared");
        loop_left = 40;
        ex.pause(3);
        check(ex.trigger(3, 1), "trigger loop held");
        ex.resume(3);
        // Hold part-way with a breakpoint on node 3 after a few passes.
        hooks.debugger().add_breakpoint(3, 3);
        int holds = 0;
        while (ex.tick(3) == TickResult::Paused && holds < 100) { ++holds; ex.resume(3); }
        check(holds == 40, "held before Step 3 on every pass");
        hooks.debugger().remove_breakpoint(3, 3);
        loop_left = 40;
        check(ex.trigger(3, 1), "trigger loop again");
        // Hold before the event, then step 41 nodes: 1, 2, 3, 2, 3, ... 3.
        ex.pause(3);
        check(ex.tick(3) == TickResult::Paused, "held before the event");
        for (int i = 0; i < 41; ++i) { ex.step_node(3); (void)ex.tick(3); }
        const auto path = ex.recent_path(3);
        check(path.size() == GraphExecutor::max_path, "path capped");
        check(ex.path_dropped(3) == 41 - GraphExecutor::max_path, "dropped counted");
        check(path.back() == 3U && path.front() == 2U, "oldest first, newest last (the 41st node run is Step 3)");
        const auto v = build_run_stack(snapshot_run_stack(ex, 3), 50, 10);
        // held row + 10 ran rows + More (path rest + dropped = 41 - 10)
        check(v.rows.size() == 12 && v.rows[0].kind == RunRowKind::Held, "held then ten ran rows");
        check(v.rows.back().kind == RunRowKind::More && v.rows.back().count == 31, "More counts everything not shown");
        check(describe_run_row(v.rows.back(), name_of) == "... 31 more", "More text");
        ex.stop(3);
        check(ex.path_dropped(3) == 0, "stop resets the dropped count");
    }

    // 5. build_run_stack on plain snapshots: limits, Next when not held, stopped.
    {
        RunStackSnapshot s;
        s.state = GraphRunState::Running;
        for (NodeId n = 1; n <= 8; ++n) s.queue.push_back({n, n == 1 ? 0U : n - 1, 2});
        auto v = build_run_stack(s, 3, 0);
        check(v.rows.size() == 4 && v.rows[0].kind == RunRowKind::Next && v.rows[1].kind == RunRowKind::Queued &&
              v.rows[3].kind == RunRowKind::More && v.rows[3].count == 5, "queue limit");
        s.state = GraphRunState::Paused; s.paused_at = 99;   // held node not at the front (should not happen): plain Next
        v = build_run_stack(s, 1, 0);
        check(v.rows[0].kind == RunRowKind::Next, "mismatched hold is not shown as held");
        s.state = GraphRunState::Stopped;
        check(build_run_stack(s).empty(), "a stopped snapshot lists no queue");
        s.path = {1, 2}; s.path_dropped = 5;
        v = build_run_stack(s);
        check(v.rows.size() == 3 && v.rows[0].node == 2 && v.rows[2].kind == RunRowKind::More && v.rows[2].count == 5, "dropped only More");
        RunStackSnapshot f; f.state = GraphRunState::Faulted;   // fault with no node: no Faulted row
        check(build_run_stack(f).empty(), "fault without a node");
    }

    // 6. Labels: names cut to valid UTF-8, control characters, empty names.
    {
        const NodeNameFn none;
        check(run_node_label(7, none) == "#7", "no name callback");
        check(run_node_label(7, [](NodeId) { return std::string(); }) == "#7", "empty name");
        check(run_node_label(7, [](NodeId) { return std::string("A\tB\n"); }) == "#7 A B ", "control characters");
        check(run_node_label(7, [](NodeId) { return std::string("x\xff" "y"); }) == "#7 x?y", "bad byte");
        check(run_node_label(7, [](NodeId) { return std::string("\xc0\xaf"); }) == "#7 ??", "overlong");
        const std::string jp = "\xe3\x83\x97\xe3\x83\xaa\xe3\x83\xb3\xe3\x83\x88";   // 4 x 3 bytes
        std::string long_name;
        for (int i = 0; i < 20; ++i) long_name += jp;
        const auto label = run_node_label(1, [&](NodeId) { return long_name; });
        check(label.size() <= 3 + 48 + 3 && label.substr(label.size() - 3) == "...", "long name cut");
        const std::string body = label.substr(3, label.size() - 6);
        check(body.size() % 3 == 0, "cut on a whole character");
        RunStackRow r; r.kind = RunRowKind::Queued; r.node = 4; r.from = 0;
        check(describe_run_row(r, none) == "Then #4 (event)", "event origin text");
    }

    // 7. Random graphs: the queue always matches pending(), the path never
    //    exceeds the cap, and the view never lists more than asked.
    {
        std::mt19937 rng(1234);
        for (int round = 0; round < 300; ++round) {
            BlueprintExecutionHooks hooks;
            GraphExecutor ex(types, hooks);
            GraphDocument g; g.id = 10;
            const NodeId count = 2 + rng() % 8;
            g.nodes.push_back(node(1, Event));
            for (NodeId n = 2; n <= count; ++n) g.nodes.push_back(node(n, rng() % 3 == 0 ? Seq : Step));
            g.connections.push_back(wire(1, 2, 2, 1));
            for (NodeId n = 2; n < count; ++n) {
                const NodeId to = n + 1 + static_cast<NodeId>(rng() % (count - n));
                g.connections.push_back(wire(n, 2, to, 1));
                if (g.nodes[n - 1].type_id == Seq && to + 1 <= count) g.connections.push_back(wire(n, 3, to == count ? count : to + 1, 1));
            }
            if (!ex.load(g).ok()) continue;
            for (NodeId n = 2; n <= count; ++n) if (rng() % 3 == 0) hooks.debugger().add_breakpoint(10, n);
            (void)ex.trigger(10, 1);
            for (int t = 0; t < 30; ++t) {
                const auto r = ex.tick(10);
                const auto q = ex.run_queue(10);
                if (q.size() != ex.pending(10)) { check(false, "queue size matches pending"); break; }
                if (ex.recent_path(10).size() > GraphExecutor::max_path) { check(false, "path capped"); break; }
                if (r == TickResult::Paused) {
                    if (q.empty() || q[0].node != ex.paused_at(10)) { check(false, "held node first"); break; }
                    const auto v = build_run_stack(snapshot_run_stack(ex, 10), 3, 3);
                    if (v.rows.size() > 8 || v.rows[0].kind != RunRowKind::Held) { check(false, "view limits"); break; }
                    if (rng() % 2) ex.step_node(10); else ex.resume(10);
                } else break;
            }
        }
    }

    if (failures) { std::fprintf(stderr, "%d check(s) failed\n", failures); return 1; }
    std::puts("blueprint_run_stack_test: all checks passed");
    return 0;
}
