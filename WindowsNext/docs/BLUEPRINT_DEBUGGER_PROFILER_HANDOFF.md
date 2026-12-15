# Blueprint debugger and profiler — integration handoff

Status: shared Core implementation committed on `codex/windows-integrated`; application/graph-executor wiring and test execution remain pending.

## New implementation files

- `WindowsNext/Source/Core/blueprint_debugger.hpp`
- `WindowsNext/Source/Core/blueprint_profiler.hpp`
- `WindowsNext/Tests/blueprint_debugger_profiler_test.cpp`

Both headers now require C++20 and are header-only. They use `std::span`, `std::ranges::sort` and C++20 concepts. The application-wide CMake standard remains C++17 to avoid silently changing unrelated targets; the focused debugger/profiler regression target explicitly requests `cxx_std_20`. Any application target that includes these headers must also be compiled as C++20.

## Debugger integration contract

Include `blueprint_debugger.hpp` and create one `mtb::blueprint::BlueprintDebugger` owned by the Blueprint execution session.

- Before dispatching a node, call `should_break_before(graph_id, node_id)`. If true, do not execute the node until the UI resumes the session.
- Call `on_node_started(graph_id, node_id, timestamp_ns, thread_tag)` when execution actually begins.
- Call `on_node_finished(graph_id, node_id, failed, timestamp_ns, thread_tag)` after execution, including failure paths.
- For frame/tick-based graphs, call `on_graph_tick_finished(graph_id)`; this is the boundary that completes StepGraph.
- Bind Run/Pause/Step Node/Step Graph/Stop UI actions to the matching control methods.
- Read `snapshot()` for the current state and `events()` or `events_for(graph_id)` for the bounded trace history.
- Breakpoint identity is the graph/node pair. Event history is bounded; `dropped_events` exposes overwritten older events.

The debugger does not itself own or suspend worker threads. The executor must cooperatively stop at the pre-dispatch gate and avoid blocking UI threads.

## Profiler integration contract

Include `blueprint_profiler.hpp` and create one `mtb::blueprint::BlueprintProfiler` per debug/profiling session.

Wrap node execution with:

```cpp
auto timing = profiler.measure(graph_id, node_id);
// execute node body here
```

For an error flag:

```cpp
bool failed = false;
{
    auto timing = profiler.measure(graph_id, node_id, failed);
    // execute node; set failed = true on failure
}
```

Or record a known duration with `record(graph_id, node_id, elapsed_ms, failed)`.

- `snapshot(graph_id)` returns node profiles sorted by descending total time.
- `summary(graph_id)` returns node count, call/failure totals, total node time and slowest node.
- `export_csv(stream, graph_id)` exports a profile report.
- `reset(graph_id)` clears one graph; `reset()` clears all profiles.

Instrumentation should be optional/configurable for release performance. Avoid logging every node execution to the UI thread; take snapshots at a controlled refresh rate.

## Build and verification

A CTest target named `blueprint_debugger_profiler_test` has been registered under `MTB_FULL_TEST_SUITE` and explicitly compiles as C++20. The test also covers the `std::span` batch APIs. Configure with `-DMTB_FULL_TEST_SUITE=ON`, build that target, then run:

```sh
ctest --test-dir <build-dir> -R blueprint_debugger_profiler_test --output-on-failure
```

This repository integration has not yet been built or tested in this environment. Claude owns CMake/Windows GUI wiring. Please record actual compiler and test output before marking it passed.

## Remaining work

1. Connect the execution hooks to the real Blueprint graph executor.
2. Connect GUI controls, breakpoint gutter/context menu, call stack and variable inspection.
3. Add graph variable snapshots and safe watch expressions; these require the graph runtime's actual value model.
4. Add profiler display, per-node heat map, frame/tick aggregation and CSV export action.
5. Run the focused CTest target and Windows GUI smoke test.
6. Add interpreter/native-compiled execution parity tests when both runtimes exist.

## C++20 execution instrumentation adapter

Added `Source/Core/blueprint_execution_hooks.hpp` as a shared-Core adapter. It composes the debugger and profiler without imposing a graph representation or owning the executor. Added `Tests/blueprint_execution_hooks_test.cpp` and registered it as a C++20 CTest target under `MTB_FULL_TEST_SUITE`.

Executor integration contract:

1. Before dispatching a node, call `hooks.before_node(graph_id, node_id)`. A true result means the executor must stop dispatching and enter its own paused/wait state; this adapter does not block an execution thread.
2. Immediately around actual node execution, create `auto scope = hooks.begin_node(graph_id, node_id)`.
3. Call `scope.mark_failed()` when node execution fails. Scope destruction records the terminal debugger event and timing sample.
4. Call `hooks.graph_tick_finished(graph_id)` after a graph tick to complete Step Graph behavior.
5. Connect debugger UI commands to `pause`, `resume`, `step_node`, `step_graph`, and `stop`. Read snapshots/events and profiler snapshots for display.

The adapter and its focused test are committed. Repository tree inspection found no existing Blueprint graph executor implementation to patch directly. Therefore, do not claim the runtime or GUI is fully wired until the actual executor and Blueprint UI files are identified and connected by the application owner. The project-wide CMake language standard remains C++17; both Blueprint test targets explicitly request C++20. Any production target including these headers must also opt into C++20.


## Versioned graph document foundation

Added `Source/Core/blueprint_graph_document.hpp` as the first runtime-independent graph data contract.

- Defines a versioned `GraphDocument`, graph/node/pin identifiers, typed pins, and directed connections.
- Provides deterministic structural validation for schema version, identifiers, duplicate nodes/pins/connections, endpoint existence, direction, pin type compatibility, and configurable document-size limits.
- Validation is read-only and returns structured diagnostics; it does not execute nodes, infer missing nodes, or mutate imported graph data.
- Added `Tests/blueprint_graph_document_test.cpp` and a focused C++20 CI step.
- This is a foundational contract only. Serialization, node registry resolution, required-pin semantics, cycle policy, and executor integration remain separate tasks and must be agreed with the application owner before wiring.



## Graph document serialization

Added `Source/Core/blueprint_graph_serialization.hpp` and its focused regression test.

- Defines a versioned `MTBBP` text format for the current GraphDocument schema.
- Saves graph IDs, node type IDs, pin IDs/directions/types/required flags, and directed connections.
- Loads into a temporary candidate and only replaces the caller's document after complete parsing, trailing-data checks, and structural validation.
- Applies configurable node, connection, per-node pin, and serialized-input byte limits before accepting the document.
- Rejects negative/malformed numeric tokens, unsupported format versions, invalid enum values, invalid boolean values, malformed graphs and trailing tokens.
- The format is deliberately a data-contract serializer, not yet the final project-file container or a schema migration system. Future schema versions require explicit migration handlers rather than silent reinterpretation.

Verification: the Blueprint C++20 workflow passed all four focused executables on GCC 15.2.0 with `-Wall -Wextra -Wpedantic`: debugger/profiler, execution hooks, graph document validation, and graph serialization. A first serialization run exposed incorrectly escaped whitespace character literals; this was corrected and the subsequent workflow passed.

