# Blueprint execution hooks — Claude handoff

Date: 2026-12-15
Branch: `codex/windows-integrated`
Scope: review and integration handoff only. No application executor or CMake implementation was changed by this handoff.

## Existing files verified on this branch

- `WindowsNext/Source/Core/blueprint_execution_hooks.hpp` — present (blob `214d533109b6751e6a7bee9a27397bb814743476`). It already wraps `BlueprintDebugger` and `BlueprintProfiler`, records node start/finish events, detects escaping exceptions with `std::uncaught_exceptions()`, exposes `mark_failed()`, breakpoint query, pause/resume, step-node, step-graph and stop operations.
- `WindowsNext/Source/Core/blueprint_debugger.hpp` — present. C++20, bounded event history, breakpoints, run modes and snapshots.
- `WindowsNext/Source/Core/blueprint_profiler.hpp` — present. C++20, `Scope(BlueprintProfiler&, GraphId, NodeId, bool&)`, `default_ema_alpha = 0.20`, `default_max_profiles = 65'536`, record/batch/snapshot/CSV APIs.
- `WindowsNext/Tests/blueprint_execution_hooks_test.cpp` — present (singular `_test`, not `_tests`). Covers failed scopes, event ordering, profile counts, breakpoints, resume, node/graph stepping, stop state and exception detection.
- `WindowsNext/Tests/blueprint_debugger_profiler_test.cpp` — present. Covers bounded debugger events, breakpoint/run modes, batch profiling, statistics, scope failure, CSV export and reset.
- `WindowsNext/CMakeLists.txt` — already registers `blueprint_debugger_profiler_test` and `blueprint_execution_hooks_test` once each; the execution-hooks test target explicitly requests C++20. Do not add a duplicate target. Existing application global C++ standard is C++17; preserve it unless the owner approves a change.

## Profiler review findings

The assumed `BlueprintProfiler::Scope` constructor and default constants exist. Before calling the profiler production-hardened, review these points:

1. Make the scope destructor explicitly `noexcept` and contain any exception from `record()` so instrumentation cannot terminate the host application during stack unwinding.
2. Guard `NodeProfile::failures` and `dropped_samples_` increments against unsigned overflow.
3. Consider whether aggregate summary totals need overflow handling.
4. Keep the `failed` reference lifetime valid. In the current hooks adapter, `failed_` is declared before `profiler_scope_`, so reverse member destruction destroys the profiler scope first; preserve that ordering.

## Integration boundary

This is a debugger/profiler instrumentation adapter, not the Blueprint execution engine. The graph executor must call `before_node(graph,node)` before dispatch and must honor `true` by pausing dispatch; it must create a `NodeScope` around each actual node invocation and call `graph_tick_finished(graph)` after a graph tick. Do not imply that pause/step controls work end-to-end until an executor consumes these hooks.

The owner supplied a partial diff proposing `NodeExecutionStatus`; its name function was only a placeholder and no complete API or tests accompanied it. Do not merge that fragment as-is. Add a status enum only if the Stage 1 executor has a concrete return contract requiring it.

## Claude actions requested

1. Keep ownership of the large Blueprint execution engine, application UI, CMake and CI as defined in `PARALLEL_WORK.md`.
2. Review the existing hooks and profiler findings above; avoid duplicating existing test targets.
3. Implement Stage 1 Blueprint execution engine integration: graph/node dispatch, hook invocation, pause/breakpoint honoring, step semantics, error propagation and per-tick completion.
4. Add focused tests for actual executor behavior (not only the instrumentation wrapper), including nested scopes and multiple graph IDs.
5. Run the focused CMake build and CTest target(s), then report exact commands and results. No tests are claimed as run by this handoff.


## Follow-up Core hardening — 2026-12-15

Codex made a separate profiler reliability change after the initial handoff:

- `WindowsNext/Source/Core/blueprint_profiler.hpp`: `BlueprintProfiler::Scope::~Scope()` is now explicitly `noexcept`; it catches all exceptions around elapsed-time calculation and recording. Profiling remains observational and cannot propagate an instrumentation exception through graph-node destruction or stack unwinding.
- `WindowsNext/Tests/blueprint_debugger_profiler_test.cpp`: added compile-time checks for the nothrow destructor and nothrow move construction, plus a runtime check that moving a scope records exactly one sample.
- Existing CMake target `blueprint_debugger_profiler_test` already registers this test under `BUILD_TESTING AND MTB_FULL_TEST_SUITE`, with C++20. No CMake edit was needed.

Commits: profiler fix `cbd5fe5e61adce62e3956e61b9c8d62f2d3211da`; test `a82df7de7ceb3d3d9895213dfd5036bfc88721b1`.

Verification status: files were fetched back from GitHub after the writes. No Actions run was returned for the test commit and no local compiler/build environment was invoked, so compilation and CTest remain unverified. Claude should run `cmake --build <build-dir> --target blueprint_debugger_profiler_test` and `ctest --test-dir <build-dir> -R blueprint_debugger_profiler_test --output-on-failure` on the coordinated integration branch.


## Profiler aggregate-counter hardening — 2026-12-15

A further follow-up was committed:

- `blueprint_profiler.hpp`: dropped-sample increments now saturate at `size_t` maximum instead of wrapping. Summary call/failure totals use saturating 64-bit addition, and summary total elapsed time clamps to the largest finite double if aggregation would overflow.
- `blueprint_debugger_profiler_test.cpp`: added a cross-graph summary assertion to verify aggregation includes each graph exactly once.
- Commits: implementation `9793bcc1d8a42083c19c8aab706cd8b7810a04fe`; regression test `ea45d7067c2535ae39d0c86992aeab741f80cbb1`.
- GitHub Actions run `49438410926` (Blueprint C++20 regression) was observed in progress; the profiler build step had started and the test step had not yet run at the time of this note. Do not mark passed until the run completes successfully.


## Regression expectation correction — 2026-12-15

The first C++20 workflow compiled `blueprint_debugger_profiler_test.cpp` successfully but its test executable returned code 12 at the graph-1 summary assertion. Log review showed the assertion had omitted the two node profiles inserted by the initial batch sample. Corrected expected graph-1 totals to 5 nodes / 6 calls / 3 failures, and all-graph totals (after adding graph 2) to 6 nodes / 7 calls / 3 failures. Test correction commit: `fc4b866afdd8e2bcdf99d0da1521774e696925ac`. A new workflow run was not yet visible when this note was written; do not claim the corrected test passes until CI confirms it.


## CI verification update — 2026-12-15

The corrected regression suite passed on commit `585890c9e4602c09656c0196453c7c9decadb3f0`. GitHub Actions run `49438569336` completed successfully: debugger/profiler compile and test passed, execution-hooks compile and test passed, graph-document compile and test passed, and graph-serialization compile and test passed. The separate Windows smoke workflow `49438569285` was still in progress at the time of this update. This confirms the focused Ubuntu/GCC C++20 regression workflow, not yet the Windows application build.
## Node execution adapter follow-up — 2026-12-15

Codex added a small execution adapter layer and expanded the existing focused test file:

- `WindowsNext/Source/Core/blueprint_execution_hooks.hpp`: adds `NodeExecutionStatus` (`Executed`, `PausedAtBreak`, `NodeFailed`), a constexpr status-name helper, and templated `execute_node(graph,node,callable)`. It checks breakpoints before invoking the callable, treats a `bool` callback returning false as failure, supports void/non-bool callbacks, catches callback exceptions at the node boundary, and records node outcomes through the existing RAII scope.
- `WindowsNext/Tests/blueprint_execution_hooks_test.cpp`: extends the already registered test with success, void callback, false return, exception containment, breakpoint non-dispatch and profiler accounting cases. No duplicate CMake target was added.
- Commits: profiler extension `b5a129985e4917f3bb6728cab09f83278969fdab`; execution adapter `c1b7bef7564edb2d35af823206a56cf84e1a447f`; expanded profiler regression source `6db782f7a9cbfcce894443bdfeaf1d4cea3bc52d`; execution adapter regression `78e17933855f2437cae2e7794317faa3fe796519`.

Verification status: GitHub files were fetched after updates. The workflow lookup returned no run for the latest test commit, so compilation and CTest are NOT verified. The prior Windows smoke run `49440374851` remained pending when checked. Claude should run the existing `blueprint_execution_hooks_test` and `blueprint_profiler_tests` targets where available, then run their focused CTest cases. Note: the CMake file already registers `blueprint_execution_hooks_test` and `blueprint_profiler_tests`; preserve the existing registrations and resolve any API/test mismatch rather than adding duplicate targets.

Integration limitation: `execute_node` is a convenience wrapper for one callable. It does not implement a full graph scheduler, graph traversal, nested graph semantics, cancellation, or multi-node StepGraph dispatch. Stage 1 executor integration remains with Claude under the ownership table.
