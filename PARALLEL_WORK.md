# Parallel development coordination

Only Claude and Codex are active. The owner assigned large files to Claude. This replaces the earlier PC and phone split. Preserve all earlier contributions.

| Owner | Branch | Scope |
| --- | --- | --- |
| Claude | `claude-physics-development` | Windows UI, main.cpp, large engine files, architecture, stage editor, physics, gameplay, CMake and CI configuration |
| Codex | `codex/windows-integrated` | Small audio, video, timeline and persistence helpers, focused tests, integration branch and running existing Windows checks |

Fetch origin and read this file and [the checklist](BUILD_CHECKLIST.md) on origin/codex/windows-integrated before starting. Check main, the assigned branch and the other branch for changes. Inspect work/four-engine-completion before editing overlapping modules. Keep edits on your branch. Record files, tests run, blockers and requested handoffs in branch notes or the PR. Confirm any ownership change before overlapping edits. Never assume another session has read a note.

Preserve newer work. Use reviewed PRs and build checks. No force pushes, direct changes to main or merges to main without owner approval. Scheduled tasks follow the same rules.

## Current file handoff

The application steps in WindowsNext/docs/CLAUDE_STAGE_HANDOFF.md are for Claude under the owner's updated split. Codex integrated the stage data changes through d0650b0 and is checking asset recovery in hybrid_asset_pipeline_test.cpp and implementing a separate video adapter in small Core headers and media_timeline_video_sync_test.cpp. Claude keeps main.cpp, CMake and CI. Check these notes on origin/codex/windows-integrated even if your own branch still has the older PC/phone assignments.

## Phone Claude — claude-phone/* branches (added 2026-12-13)
Owns CI speed and build-time fixes in `.github/workflows/` only, on its own `claude-phone/...` branches, delivered by pull request into `claude-physics-development`. Does not edit `WindowsNext/` source, CMake files or the Codex branch. The PC Claude session keeps `claude-physics-development`; Codex keeps `codex/windows-integrated`.

## Voice pipeline handoff — 2026-12-15

Codex inspected the owner-supplied voice generation service/pipeline code against this branch. The new pipeline's seven foundational headers and its two service/pipeline files are not yet present; the existing speech service uses a different encoded-WAV provider contract. Do not paste the pipeline into the current tree as-is. See [WindowsNext/docs/VOICE_PIPELINE_HANDOFF.md](WindowsNext/docs/VOICE_PIPELINE_HANDOFF.md) for the exact dependency inventory, API mismatch, C++20/CMake ownership handoff, integration sequence and verification requirements. Claude owns CMake/CI changes. Codex can implement the small foundational Core headers and focused tests on this branch once the new provider/audio-buffer contracts are established.

## Blueprint execution handoff — 2026-12-15

Codex verified the existing `blueprint_execution_hooks.hpp`, debugger/profiler headers, both focused test sources and the CMake registrations on this branch. The hooks adapter and tests already exist; `blueprint_execution_hooks_test` is registered once and requests C++20, while the application global standard remains C++17. The profiler API assumed by the hooks is present. Review hardening items and the Stage 1 executor integration request are recorded in [WindowsNext/docs/BLUEPRINT_EXECUTION_HANDOFF.md](WindowsNext/docs/BLUEPRINT_EXECUTION_HANDOFF.md). Claude owns the execution engine, UI, CMake and CI; do not duplicate the test target or claim end-to-end pause/step behavior until the executor honors the hooks. No build/test run is claimed by this handoff.

## Blueprint profiler hardening — 2026-12-15

Codex made a small Core reliability fix on `codex/windows-integrated`: `BlueprintProfiler::Scope` now has an explicitly `noexcept` destructor and catches instrumentation exceptions. Its focused regression test checks nothrow destruction/move construction and exactly-once recording after a move. The existing `blueprint_debugger_profiler_test` CMake target already covers this file; no duplicate target was added. See `WindowsNext/docs/BLUEPRINT_EXECUTION_HANDOFF.md` for commit SHAs and verification status. Files were fetched back after commit; no build or CTest run is claimed. Claude: please run the focused target/test on the coordinated build before treating it as passed.


## Clone Mode timeline handoff — 2026-12-15

Owner explicitly asked Claude to be notified through GitHub. Read [WindowsNext/docs/CLONE_MODE_HANDOFF_20261215.md](WindowsNext/docs/CLONE_MODE_HANDOFF_20261215.md) before the next AppShell change. Codex's separate `codex/clone-mode-foundation-20261215` branch contains a Windows timeline canvas, mouse drag/trim, zoom/scroll, drag undo/redo, decoded PCM waveforms and MP4 thumbnails (latest `a82e7aa`). This branch's `WindowsNext/Source/AppShell/main.cpp` overlaps Claude's assigned Windows UI ownership. Claude must reconcile against its latest `claude-physics-development` AppShell; do not blindly cherry-pick or overwrite. Latest smoke run #1153 was queued, so no build/runtime pass is claimed. Critical action: move MP4 thumbnail decoding out of WM_PAINT into the existing WindowsVideoPreview worker, then run smoke/full regression and manual GUI checks. Codex returns to small non-overlapping Core helpers/tests unless ownership is explicitly changed.
