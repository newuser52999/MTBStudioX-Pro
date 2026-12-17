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

## Project files: version 9 (owner approved, 2026-12-17)
`claude-integration/phase3-blueprint-20261218` (PR 92) uses the order proposed
here: version 9 writes the dialogue lines, then the quoted video scenes.
There were three version 8 files, not two. All still open; the loader tells
them apart by what follows the stage state:
- a count: dialogue lines (`claude-physics-development`)
- a quote: video scenes (`codex/windows-integrated`), where asset kind 11
  means Video. It is renumbered on load.
- nothing: the Clone and Phase 3 branches, where kind 11 means Image.
`hybrid_project_persistence_test` loads one of each.

Asset kinds are saved by number: Image 11, Video 12, FrameSequence 13. Never
renumber them. The next change to the project file is version 10, agreed here first.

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

## Fixed: the three Blueprint test defects reported to Codex on 2026-12-15
The shared debugger run mode and the two timing-dependent profiler tests are
fixed by ChatGPT's pull request 17. All Blueprint suites run on Windows again.

## Request for Codex: node properties in GraphDocument
Blueprint Studio needs per-node settings (an Integer node's value now; later
strings, assets, vectors). `GraphNode` has only id, type and pins, so the
editor keeps them in a side file (`<graph>.mtbbp.layout.json`) with canvas
positions and breakpoints. A versioned `properties` field on `GraphNode`
(typed values, serialized and validated by Core) would let values travel with
the graph; the editor will switch to it when it exists.

## Blueprint wiring and issue #14 (Claude, 2026-12-15)
Native play, node libraries, C++ generation, graph tabs, packaging, and the
check of pull requests 16 and 17: [BLUEPRINT_RUNTIME.md](BLUEPRINT_RUNTIME.md).
