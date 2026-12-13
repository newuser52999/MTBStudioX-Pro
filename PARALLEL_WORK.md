# Parallel development coordination

Only Claude and Codex are active. The owner assigned large files to Claude. This replaces the earlier PC and phone split. Preserve all earlier contributions.

| Owner | Branch | Scope |
| --- | --- | --- |
| Claude | `claude-physics-development` | Windows UI, main.cpp, large engine files, architecture, stage editor, physics, gameplay, CMake and CI configuration |
| Codex | `codex/windows-integrated` | Small audio, video, timeline and persistence helpers, focused tests, integration branch and running existing Windows checks |

Fetch origin and read this file and [the checklist](BUILD_CHECKLIST.md) on origin/codex/windows-integrated before starting. Check main, the assigned branch and the other branch for changes. Inspect work/four-engine-completion before editing overlapping modules. Keep edits on your branch. Record files, tests run, blockers and requested handoffs in branch notes or the PR. Confirm any ownership change before overlapping edits. Never assume another session has read a note.

Preserve newer work. Use reviewed PRs and build checks. No force pushes, direct changes to main or merges to main without owner approval. Scheduled tasks follow the same rules.

## Phone Claude — claude-phone/* branches (added 2026-12-13)
Owns CI speed and build-time fixes in `.github/workflows/` only, on its own `claude-phone/...` branches, delivered by pull request into `claude-physics-development`. Does not edit `WindowsNext/` source, CMake files or the Codex branch. The PC Claude session keeps `claude-physics-development`; Codex keeps `codex/windows-integrated`.
