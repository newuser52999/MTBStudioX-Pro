# Blueprints in the application: shared nodes, native play, packaging

Owner: Claude. Branch `claude-blueprint/windows-wiring`, from
`claude-physics-development` 04db438. No Core file is changed.

## What runs where
| Piece | File | Used by |
| --- | --- | --- |
| Node library (names, pins, behaviour) | `Source/AppShell/blueprint_node_library.hpp` | editor and native app |
| Project runtime | `Source/AppShell/blueprint_project_runtime.hpp` | native play window, editor play test |
| File helpers (copy, upgrade) | `Source/Editor/blueprint_files.*` | export, Save As, duplicate, clone |

Both programs run graphs on the existing Core `GraphExecutor`
(`Core/blueprint_executor.hpp`). There is one interpreter, not two.

- **Play a project's own stage** (native "Play" or the editor's Play test):
  every `<project>/Blueprints/*.mtbbp` is loaded, On Start runs once and On
  Tick runs every frame. R restarts the graphs with the stage. The window shows
  the newest Print line, or the newest problem in red. The built-in test level
  and the Survival Horror level run no Blueprints.
- A graph that is unreadable, has unknown nodes, or whose pins differ from the
  library is reported and skipped. A graph that fails while running stops
  alone; the game and the other graphs go on. Limit: 20,000 nodes per graph
  per frame, 64 graphs per project.
- Add and Multiply fail with a message on 64-bit overflow (it was undefined
  behaviour before).

## Files
`<graph>.mtbbp` (Core format), `<graph>.mtbbp.values` (node values, read by the
runtime), `<graph>.mtbbp.layout.json` (positions, breakpoints). Older graphs
get their `.values` file when the project is opened in Blueprint Studio,
play-tested or exported. Until then the native app says so instead of running
the graph with zeros.

## Fixed here
- Export, Build Studio ZIP, Save As, Duplicate and Clone left the Blueprints
  out. They now include them, and a different graph of the same name in the
  target is never replaced (the copy is renamed).
- **Data loss:** every project starts with a graph called "Main". After
  switching projects, Blueprint Studio kept the first project's graph on
  screen and the next edit saved it over the second project's file. The
  editor self-test covers this and fails with the old code.
- An edit made within 0.4 s of saving, exporting or closing is now written.

## Blueprint Studio additions
Undo/redo (buttons, Ctrl+Z / Ctrl+Y on the canvas), duplicate node (Ctrl+D),
palette search (Enter adds the first match), profiler CSV export.

## Source check of the 11 suites in issue #14
Checked 2026-12-15 on every branch and pull request head, and by file name in
the Hugging Face dataset root and the owner's Downloads and MTBStudioX PRO
folders.

| Suite reported passing | Source on GitHub | Result here (g++ 13, strict warnings) |
| --- | --- | --- |
| blueprint_debugger_profiler_test | yes | pass; timing defect on Windows, DISABLED there |
| blueprint_execution_hooks_test | yes | **fails** (exit 1); DISABLED in CTest |
| blueprint_profiler_tests | yes | **fails** (exit 1); DISABLED in CTest |
| blueprint_execution_context_test | **no** | not run |
| blueprint_node_registry_test | **no** | not run |
| blueprint_execution_queue_test | **no** | not run |
| blueprint_graph_scheduler_test | **no** | not run |
| blueprint_flow_control_test | **no** | not run |
| blueprint_runtime_executor_module_test | **no** | not run |
| event dispatcher test | **no** | not run |
| execution validation test | **no** | not run |

The two failures are the defects already described in `WORK_SPLIT.md` (Core,
ChatGPT's). A pass reported elsewhere must come from newer sources than the
ones committed here.

## For ChatGPT: how to deliver the missing suites
1. Commit the headers to `WindowsNext/Source/Core/` and the tests to
   `WindowsNext/Tests/` as `blueprint_<name>_test.cpp` (or `_tests.cpp`).
2. Nothing else is needed: CMake, CTest, the Windows smoke run and the Linux
   strict and sanitizer run pick them up by name.
3. **Decision needed before wiring `blueprint_runtime_executor.hpp`:** it
   overlaps the Core `GraphExecutor` that the editor and the native app use.
   Please compare the two first (per-graph pause and step, pure-node
   evaluation, run limits), and say which one stays. If the new one replaces
   it, `register_nodes()` and `ProjectBlueprints` are the only places to port
   besides Blueprint Studio's run controls.
