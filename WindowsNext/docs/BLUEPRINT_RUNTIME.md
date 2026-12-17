# Blueprints in the application: shared nodes, native play, packaging

Owner: Claude. Core changes here are only those of pull request
17 (ChatGPT).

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

## Node libraries
| Library | Nodes | Backed by |
| --- | --- | --- |
| Shared | events, Print, Integer, math, logic, Branch, Sequence, Do Once, Counter | the interpreter |
| Game | Player Position, Player Status, Player Jump, Player Move | `stage::StagePlay`, through `AppShell/blueprint_play.hpp` |
| Movie | Timeline Info (clips, dialogue lines, length) | the project's timeline and dialogue |

Game nodes work in native play and the editor's Play test. Anywhere else they
stop the graph and say there is no running stage; they never return made-up
values. A key the player holds wins over Player Move.

3D Asset, Animation and Simulation have no nodes yet: the specification says a
node must not exist before its backing service does, and those studios have no
shared runtime service for a graph to call.

## C++ from a graph
`AppShell/blueprint_cpp_generator.hpp` writes a C++ class for a graph; the C++
tab in Blueprint Studio shows it and saves it to `Blueprints/Native/` with the
one header it needs (`blueprint_native.hpp`, standard library only).

- Same order, values, limits and error messages as the interpreter. What cannot
  be reproduced exactly (a value that depends on itself, a chain over 256
  nodes, an execution wire into a value pin) is refused, naming the node.
- `native_blueprint_parity_test` compares both on 206 graphs, with and without
  a game, frame by frame. CMake generates and compiles that C++ in the same run.

## Compiled graphs (owner's go-ahead, 2026-12-15)
**Build for play** in the C++ tab compiles the graph with the Visual Studio C++
tools already on the PC, into `Blueprints/Native/<class>.<key>.dll`. The native
app can then run that instead of interpreting the graph. Compiled graphs are
native code, so:

- Opening a project never loads, runs or asks about them. Only **Play** does,
  and only after the owner chooses Yes. No is the default, and the stage then
  plays with interpreted graphs.
- An approval covers one exact file (SHA-256) in one project folder. It is kept
  in `%LOCALAPPDATA%\MTBStudioX Pro\approved compiled Blueprints.txt`, never in
  the project. A changed, replaced or copied file asks again.
- The file is held open against changes, hashed, compared with the approval and
  only then loaded. Before that, none of its code runs. Its own imports resolve
  from Windows only, never from the project folder.
- The key in the file name comes from the graph and its values. After an edit
  the old file no longer matches, and the graph is interpreted until it is
  built again.
- The library boundary is plain C, so the app and the library may use different
  C++ runtimes. Errors are reported as the interpreter reports them.
- The editor always interprets, so breakpoints and the profiler keep working.
- Export, Build Studio ZIP, duplicate and clone leave compiled files out. Those
  copies run interpreted.

An approved library is **not** sandboxed: it can do whatever the app can. The
prompt says so. Code: `native_blueprint_trust.hpp`, `native_blueprint_library.hpp`
(AppShell) and `native_build.*` (Editor).

## Graph tabs
Opening a graph adds a tab; each tab keeps its own undo history. Only the graph
on screen runs, so switching tabs stops a run. Closing a tab keeps the file.

## Core sources from pull requests 16 and 17 (checked 2026-12-15)
| Pull request | Linux (g++ 13, strict, ASan and UBSan) | Windows (MSVC, /W4 /WX) |
| --- | --- | --- |
| 17, debugger and profiler repairs | all 7 suites pass | all pass in the Windows smoke run |
| 16, recovered sources, at f87f18a | its 7 tests pass | its 7 tests pass; 10 of 11 headers compile |

- **Pull request 17 is included in this branch.** It fixes the shared run mode
  in `BlueprintDebugger`, so the three suites that were DISABLED run again.
- **Pull request 16 is not included.** Its debugger, profiler and hooks replace
  the ones here with a different interface, and nothing uses its other headers.
- **Defect in pull request 16:** `blueprint_runtime_executor.hpp` line 203 calls
  `hooks_.pause(graph, node)`, but the hooks header in the same pull request
  takes only the graph. It does not compile with either compiler. Calling
  `hooks_.debugger().pause(graph_id, node_id)` there makes it compile with g++.
- The Windows smoke runs on pull request 16 are green but build no Blueprint
  file: its base, `module-integration`, has no Blueprint entries in CMake. The
  real check is the branch `claude-blueprint/pr16-msvc-check` (not for merging).
- Still no source for six tests: execution context, node registry, flow control,
  runtime executor, event dispatcher, execution validation.

The interpreter stays Core's `GraphExecutor` (owner decision, 2026-12-15).
New `Tests/blueprint_<name>_test.cpp` files are built and run without any
CMake or CI edit.
