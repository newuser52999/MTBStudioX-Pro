# Blueprint Core source-recovery test record — 2026-12-15

## Provenance

Source recovered from owner's uploaded conversation/Library files, with original source preserved in separate commits. The local validation harness used:
- `blueprint_debugger.hpp`: uploaded `Pasted text(20261215-024354).txt` (882 lines; newer graph-isolated implementation).
- `blueprint_execution_context.hpp`: `Pasted text(20261215-025605).txt`.
- `blueprint_node_registry.hpp`: `Pasted text(20261215-030026).txt`.
- `blueprint_execution_queue.hpp`: `Pasted text(20261215-030513).txt`; recovery branch adds an explicit `<iterator>` include.
- `blueprint_graph_scheduler.hpp`: `Pasted text(20261215-031011).txt`.
- `blueprint_profiler.hpp`, `blueprint_execution_hooks.hpp`, plus their tests: split at exact `#pragma once` and compilation-unit boundaries of `Pasted text(20261215-021618).txt`.
- `blueprint_debugger_profiler_test.cpp`: code portion of `Pasted text(20261215-022444).txt` before the appended patch/diff.
- Queue and scheduler tests: `Pasted text (2)(1).txt` and `Pasted text(20261215-031056).txt`.

## Actual execution

Test host: Linux, g++ (Debian 14.2.0-19) 14.2.0, optimized C++20.

Compile flags (each test compiled separately):

```
g++ -std=c++20 -O2 -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror -pthread -I Source/Core Tests/<test>.cpp -o <test>
```

| Source test | Compile | Run | Exit |
| --- | --- | --- | --- |
| `blueprint_debugger_profiler_test.cpp` | PASS | PASS | 0 |
| `blueprint_execution_hooks_test.cpp` | PASS | PASS | 0 |
| `blueprint_profiler_tests.cpp` | PASS | PASS | 0 |
| `blueprint_execution_queue_test.cpp` | PASS | PASS (ALL PASSED) | 0 |
| `blueprint_graph_scheduler_test.cpp` | PASS | PASS (ALL PASSED) | 0 |

No warnings or errors with strict `-Werror` flags. This is a *local test of the recovered source set*, not GitHub Actions or MSVC verification.

## Unverified / integration safety

- Six remaining reported suites are not yet committed: execution context, node registry, flow control, runtime executor, event dispatcher, execution validation. Some tests previously appeared only inline in conversation and were not in the available user uploads.
- The recovered `blueprint_debugger.hpp`, `blueprint_profiler.hpp`, `blueprint_execution_hooks.hpp` have APIs materially different from the older versions used by Claude's existing `GraphExecutor`. **Do not blindly overwrite the live Core trio**; compare APIs and test a migration.
- `blueprint_runtime_executor.hpp` is candidate/reference only, **not** wired into the Windows native app/Qt editor; existing `GraphExecutor` remains active.
- This draft source branch does not modify AppShell, Editor, CMake, CI, packaging or the default branch. It must not be merged without a checked integration plan and Windows validation.
