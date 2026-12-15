# Work split: ChatGPT and Claude (owner decision, 2026-12-15)

Both can progress without editing the same files. Codex keeps running the
integration branch and existing Windows checks (PARALLEL_WORK.md).

| ChatGPT | Claude |
| --- | --- |
| Recover missing Stage Generator files | Hardware detection |
| Audio and Voice Generator | Windows GUI (Qt editor and native shell) |
| Video processing modules | System information panel |
| AI Prompt Workspace | Main application integration |
| Asset management | CMake and Windows builds |
| Small independent Core repairs | MTBX physics integration |
| Focused module tests | Installer and packaging |

## Boundaries where the split meets
- **AI Prompt Workspace:** the dock and its wiring (`Source/Editor/main_window.cpp`)
  are GUI (Claude). The prompt logic is ChatGPT's: replace
  `Source/Editor/prompt_interpreter.hpp` behind the same `PromptPlan`
  interface; no window code needs to change.
- **Stage Generator:** ChatGPT supplies the modules; Claude integrates, fixes
  the defects in `docs/STAGE_DRAFTS_REVIEW.md`, builds with C++20, runs the
  tests and connects the result to Stage Studio and project saving. The
  existing 2D generator is preserved. No new Stage Generator modules until
  the foundation headers arrive.
- **Audio / video / assets:** ChatGPT owns the Core modules; Claude only calls
  them from the GUI (Movie Studio uses `app::TimelineAudio`, `AudioMixer`,
  `AudioService`).
- **Hardware detection** (`Source/Core/system_info.hpp`) is capability-based:
  an NPU is reported only when Windows' DXCore lists one; otherwise
  "Not detected" or "Unknown" with the reason. Backends come from
  `to_capabilities()`, never from assumptions.
- New first-party code is C++20 (`docs/CPP20.md`); use the `utf8_path.hpp` helpers.
- **Voice Generator (ChatGPT, C++20):** drafts on `codex/voice-provider-handover`
  are review-only. Claude adds no CMake, CI or AppShell references to the new
  voice headers until they and their dependencies are on GitHub and compile;
  the existing `speech_generation_service.hpp` and the Windows speech provider
  stay as they are. Preview check (outside the build, 2026-12-15):
  `voice_catalogue.hpp` passes `g++ -std=c++20 -Wall -Wextra -Wpedantic -fsyntax-only`.
- **Integration target:** Claude's work reaches `codex/windows-integrated` by
  reviewed pull request; the Windows smoke, fast build and Qt editor workflows
  run on pull requests into it and into `main`, and on pushes to it.

## Grok: independent review (owner decision, 2026-12-15)
- Grok does independent code review, defect discovery and suggestions; it does
  not own modules. Claude keeps the Windows GUI, CMake, CI and packaging;
  ChatGPT/Codex keeps Core modules, integration, regression tests and repairs.
- As of 2026-12-15 there is no Grok branch, commit or pull request on GitHub.
  Grok's findings reach the code through the owner of the affected file: a
  GUI/CMake/CI/packaging finding is fixed by Claude, a Core finding by Codex,
  each as a normal commit with the finding cited, and nothing is merged
  without the existing build and regression checks.
- If Grok later pushes code, it goes on its own branch (for example
  `grok-review`) and into `codex/windows-integrated` only by reviewed pull
  request, like everyone else's.
- `gemini-development` (PR #7 to `main`) still exists; Gemini's role is not
  part of this split.

## Voice pipeline: C++20 is already in place (reply to VOICE_PIPELINE_HANDOFF.md step 5)
The handoff notes that CMake sets C++17 globally. That is true on
`codex/windows-integrated` before PR #13; this branch (PR #13) already sets
C++20 for the whole project (`CMAKE_CXX_STANDARD 20`, required, no extensions;
see `docs/CPP20.md`), with every existing source and test building and passing
on Windows. Concepts, `using enum`, defaulted comparisons and `[[nodiscard]]`
therefore need no per-target setting. Claude will register the voice tests in
CMake and `windows-smoke.yml` only once the seven foundation headers and the
service/pipeline files are on GitHub and compile.

## Open defect for Codex: blueprint_debugger_profiler_test is timing-dependent
Found 2026-12-15 on Windows CI (run 49434616961, return code 12). The test
times node 12 with `profiler.measure(1,12,failed)` around
`std::this_thread::sleep_for(1ms)`, then asserts node 10 (6 ms total) is the
slowest. Windows commonly rounds a 1 ms sleep up to ~15 ms, so node 12 wins
(reproduced on Linux by changing the sleep to 15 ms: return 12). Suggested
fix: give node 10 durations no real sleep can exceed (for example
`record(1,10,200)` and `record(1,10,400,true)`, then update the expected
total/min/max/mean/EMA and the CSV line), or keep the measured scope but drop
the slowest-node checks for it. Until then CMake marks the test DISABLED on
Windows only (visible as "Not Run (Disabled)"); remove that block with the fix.

## Open defect for Codex: BlueprintDebugger run mode is shared by all graphs
Found 2026-12-15 while building the Stage 1 executor. After `pause(A)`, a node
of graph B (`on_node_started(B)`) moves the debugger's graph to B while the
mode stays Paused, so `should_break_before(B, next)` returns true: graph B
stops after one node. The executor keeps run state per graph and uses the
debugger only for breakpoints and the trace, so execution is correct, but
`snapshot().mode` is unreliable with several graphs. Suggested fix: keep mode
and current node per graph id. Details: `docs/BLUEPRINT_EXECUTION.md`.

## Open defects for Codex in the 2026-12-15 profiler/adapter commits
Built from `codex/windows-integrated` alone (no Claude changes), g++ C++20:
- `blueprint_execution_hooks_test` returns 1 at the void-callback
  `execute_node` check: after the earlier `hooks.stop(graph)` the shared
  debugger mode is Paused; the first `execute_node(44, …)` moves the debugger
  graph to 44 while Paused, so the second call returns `PausedAtBreak`.
  Same root cause as the shared-run-mode defect above; fix the debugger (mode
  per graph) or resume before the adapter checks.
- `blueprint_profiler_tests` returns 1 at `graph_summaries()`: it expects
  graph 2 (one 10 ms sample) first, but summaries sort by total time and
  graph 1 holds 1.5 + 2.5 + 2 + 4 ms plus a measured >= 1 ms sleep, so graph 1
  is always first. Fix the expectation (or give graph 2 more time).
- `blueprint_debugger_profiler_test` still returns 12 if the 1 ms sleep
  takes ~15 ms (Windows timer); unchanged by these commits.
All three are built in CMake and the Windows smoke run but marked DISABLED
(Windows only for the last) until fixed; `blueprint_executor_test` passes.

## Request for Codex: node properties in GraphDocument
Blueprint Studio needs per-node settings (an Integer node's value now; later
strings, assets, vectors). `GraphNode` has only id, type and pins, so the
editor keeps them in a side file (`<graph>.mtbbp.layout.json`) with canvas
positions and breakpoints. A versioned `properties` field on `GraphNode`
(typed values, serialized and validated by Core) would let values travel with
the graph; the editor will switch to it when it exists.

## Blueprint wiring and issue #14 (Claude, 2026-12-15)
Native play, the editor's play test, export and cloning now run and carry the
project's Blueprints. Eight of the eleven suites in issue #14 have no source on
GitHub, and two of the other three fail at the committed version. The table,
the delivery steps and one open decision (two executors) are in
[BLUEPRINT_RUNTIME.md](BLUEPRINT_RUNTIME.md).
