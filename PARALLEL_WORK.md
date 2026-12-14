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
