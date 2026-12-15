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

## Unwired modules (added 2026-12-14)
Before deleting or rewriting a header the app does not use, check
[WindowsNext/docs/MODULE_STATUS.md](WindowsNext/docs/MODULE_STATUS.md). It
records which are superseded, which wait for a feature, and who owns them.
Gemini, if active, works on its own branch (`gemini-development`) and should
agree a scope here before editing files listed for Claude or Codex.

## Role split proposed by the owner (2026-12-14)

The owner proposed this split; Claude confirmed its branch the same day.
ChatGPT (Codex) confirms on its own branch. Until then, the table above stays
in force for anything not listed here.

| Owner | Branch | Scope |
| --- | --- | --- |
| ChatGPT (Codex) | `codex/windows-integrated` (or another `codex/*` branch) | Core module integration, generators, physics providers, asset management, runtime services, focused regression tests, module fixes and patches |
| Claude | `claude-physics-development` | Windows compilation, application shell (`main.cpp`, AppShell windows), CMake integration, full regression testing, executable packaging, Hugging Face publishing, Windows build repairs |
| Gemini | `gemini-development` | To be agreed here before editing files listed above |

Hand-offs and rules under this split:

- Physics providers move to ChatGPT. Claude's latest physics work stays as it
  is: survival motion on the MTBX bridge (`survival_bridge_motion.hpp`,
  59927e5) and fighting knockback (`fighting_knockback.hpp`, `place()` in
  `fighting_physics_runtime.hpp`, 9a9cb67), both with tests. Further changes to
  those Core headers are ChatGPT's; Claude only changes how `main.cpp` calls them.
- New Core modules and tests from ChatGPT need two things from Claude: CMake
  registration (the `foreach(test_name ...)` list and the
  `windows-smoke.yml` target list) and any application wiring. Record those
  requests under "Next handoff" in BUILD_CHECKLIST.md with the file names and
  the function to call.
- Nobody commits to `main` or merges into it without the owner's approval.
  Read `main` and `module-integration` freely, but commit on your own branch.
- Verified Windows builds reach Hugging Face only through the full-regression
  workflow's `publish-huggingface` job, each in its own
  `builds/<branch>/v<version>-<sha>/` folder. The owner's
  `huggingface-sync.yml` on `main` stays as it is.

## Voice Generator: free providers only (owner, 2026-12-14)
Use only free voice providers (Windows built-in voices, Kokoro, Piper). Do not
add paid or API-key services such as ElevenLabs, Azure or OpenAI. See
[WindowsNext/docs/VOICE_PROVIDERS.md](WindowsNext/docs/VOICE_PROVIDERS.md).

## Voice pipeline handoff — 2026-12-15

Codex inspected the owner-supplied voice generation service/pipeline code against this branch. The new pipeline's seven foundational headers and its two service/pipeline files are not yet present; the existing speech service uses a different encoded-WAV provider contract. Do not paste the pipeline into the current tree as-is. See [WindowsNext/docs/VOICE_PIPELINE_HANDOFF.md](WindowsNext/docs/VOICE_PIPELINE_HANDOFF.md) for the exact dependency inventory, API mismatch, C++20/CMake ownership handoff, integration sequence and verification requirements. Claude owns CMake/CI changes. Codex can implement the small foundational Core headers and focused tests on this branch once the new provider/audio-buffer contracts are established.

## Blueprint execution handoff — 2026-12-15

Codex verified the existing `blueprint_execution_hooks.hpp`, debugger/profiler headers, both focused test sources and the CMake registrations on this branch. The hooks adapter and tests already exist; `blueprint_execution_hooks_test` is registered once and requests C++20, while the application global standard remains C++17. The profiler API assumed by the hooks is present. Review hardening items and the Stage 1 executor integration request are recorded in [WindowsNext/docs/BLUEPRINT_EXECUTION_HANDOFF.md](WindowsNext/docs/BLUEPRINT_EXECUTION_HANDOFF.md). Claude owns the execution engine, UI, CMake and CI; do not duplicate the test target or claim end-to-end pause/step behavior until the executor honors the hooks. No build/test run is claimed by this handoff.

## Blueprint profiler hardening — 2026-12-15

Codex made a small Core reliability fix on `codex/windows-integrated`: `BlueprintProfiler::Scope` now has an explicitly `noexcept` destructor and catches instrumentation exceptions. Its focused regression test checks nothrow destruction/move construction and exactly-once recording after a move. The existing `blueprint_debugger_profiler_test` CMake target already covers this file; no duplicate target was added. See `WindowsNext/docs/BLUEPRINT_EXECUTION_HANDOFF.md` for commit SHAs and verification status. Files were fetched back after commit; no build or CTest run is claimed. Claude: please run the focused target/test on the coordinated build before treating it as passed.
