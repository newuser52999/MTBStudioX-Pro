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
