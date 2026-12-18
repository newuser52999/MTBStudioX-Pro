# Blueprint Studio — Stage 1 executor

Owner: Claude (execution engine, per `BLUEPRINT_EXECUTION_HANDOFF.md`).
Files: `Source/Core/blueprint_executor.hpp`, `Tests/blueprint_executor_test.cpp`.

## What it does
`GraphExecutor` runs validated `GraphDocument`s (several at once, keyed by
graph id) with node behaviour from a `NodeRegistry` (`type_id` → name +
function). It is an interpreter; the native C++ compiled path is later work.

- **Load:** `validate_graph()` first, then the executor's own checks: every
  `type_id` registered, at most one source per data input, every `required`
  data input connected. `LoadResult` names the node/pin.
- **Flow:** `trigger(graph, entry)` queues an entry node (an event; pure nodes
  cannot be entries). `tick(graph)` runs pending work until it drains (the tick
  boundary, `graph_tick_finished` is called), pauses, stops or faults.
  `NodeContext::fire(pin)` continues along an Execution output; several fires
  run in call order, each branch to completion first (Sequence semantics).
  An output wired to several inputs runs them in connection order.
- **Data:** `input(pin)` pulls the connected output. Pure nodes (no Execution
  pins) are evaluated on demand, once per dispatch, nested inside the reader;
  impure nodes' outputs are stored and read as last written (kept after stop
  for inspection, cleared on restart after a stop or fault).
- **Values:** `std::variant` of none, bool, int64, double, string (also asset
  ids) and `Vec3`.

## Debugger and profiler
Every executed node (pure ones too) runs inside a
`BlueprintExecutionHooks::NodeScope`, so the debugger trace and the profiler
record real execution, failures and exceptions included, with pure nodes
nested inside their reader. Breakpoints are the debugger's
(`add_breakpoint(graph,node)`); hitting one records `BreakpointReached`.
Pause/resume/step/stop are mirrored to the debugger's event trace.

`load()`, and a `trigger()` that restarts a stopped or faulted graph, set the
debugger's mode for that graph back to Running (2026-12-17). Before that it
stayed Paused after Stop or a reload, and the next breakpoint held the graph
without a `BreakpointReached` event in the trace. The debugger has no mode for
a fault: ask `GraphExecutor::state()`.

## Run state, pause and stepping
Run state is kept **per graph in the executor**: `Idle, Running, Paused,
StepNode, StepGraph, Stopped, Faulted`. Controls may be called from any
thread and take effect before the next node is dispatched.

| Control | Effect |
| --- | --- |
| breakpoint | stop before the node; it does not run; `paused_at()` names it |
| `pause` | hold before the next node (or the next tick if idle) |
| `resume` | continue; a node held by a breakpoint runs once without stopping again |
| `step_node` | run exactly one node, then hold; a breakpoint on the node now held does not stop the next step or resume |
| `step_graph` | run the rest of the current tick, then hold at the next tick |
| `stop` | discard pending work (state Stopped) |
| `cancel` | thread-safe stop request, honoured before the next node, also from inside a node |

Breakpoints and stepping apply to nodes with Execution pins; pure nodes run
inside their reader and cannot be held individually.
`can_hold_breakpoint(doc, node)` says which nodes can be held; Blueprint
Studio offers "Add breakpoint" only on those and drops breakpoints an older
layout saved on data-only nodes.

## Errors and limits
A node fails by returning `NodeStatus::Failed`, calling `fail(message)` or
throwing. The graph becomes Faulted, pending work is discarded and `error()`
names the innermost failing node (a failing pure node fails its reader too).
`error()` is written only when the graph faults: a reader that catches a
failing input and carries on leaves no error behind, and a later failure is
blamed on the node that actually failed.
Limits (`ExecutionLimits`) turn runaway graphs into faults instead of hangs:
nodes per tick (endless exec loops), pure evaluation depth and data cycles,
pending queue size.

## Shared debugger run mode (fixed by pull request 17)
The debugger now keeps a mode per graph (`snapshot(graph)`). What follows is why
the executor keeps its own run state as well.

`BlueprintDebugger` keeps one run mode for all graphs. After `pause(A)`, a
node of graph B calls `on_node_started(B)`, which moves the debugger's graph to
B while its mode is still Paused, so `should_break_before(B, next)` returns
true. Reproduced on 2026-12-15. The executor therefore keeps run state per
graph and asks the debugger only for breakpoints and the event trace;
`debugger().snapshot().mode` is not reliable with several graphs. A per-graph
mode in the debugger would fix it.

## Verification (2026-12-15)
- `g++ -std=c++20 -Wall -Wextra -Wpedantic -pthread` with
  `-fsanitize=address,undefined` and separately `-fsanitize=thread`: all 11
  test groups pass, no reports.
- CMake/CTest target `blueprint_executor_test`; Windows MSVC in
  `windows-smoke.yml`; Linux sanitizer builds in `blueprint-cxx20.yml`.

Next: Blueprint Studio canvas in the Qt editor driving this executor
(run/pause/step buttons, breakpoints on nodes, trace and profiler panels).
