# Parallel development coordination

## PC browser — windows-build-fix
Own WindowsNext/Source/AppShell/main.cpp, WindowsNext/CMakeLists.txt, presets and Windows CI/build fixes. Coordinate before editing Core files assigned elsewhere.

## Phone — module-integration
Own small Core modules, focused tests and integration providers. Do not edit main.cpp, shared CMake files or CI workflows without handoff to PC. Record required application/CMake wiring in branch notes for PC integration.

## Shared rules
Refresh main and assigned branch before work. Inspect existing work/four-engine-completion changes before touching overlapping modules. Preserve newer work. Commit small changes on assigned branch only; use reviewed pull requests and build checks before merging. Record tests actually run and remaining blockers. Do not assume the other chat is aware of changes until it reads GitHub. Existing scheduled work must also respect branch ownership before editing. No direct source changes on main during parallel work.

## Windows integration handoff · 2026-12-13

The owner assigned Claude the large files. For the current round this supersedes the earlier PC browser assignment. Claude has the Windows app shell (including main.cpp), large engine files, CMake, CI and stage/physics work. Review the integrated changes on origin/codex/windows-integrated before editing shared files. The baseline deb264f includes the physics provider from 28bb5a6 and the expanded test registration.

Codex owns the small timeline image and subtitle synchronization fixes on codex/windows-integrated. Reserve WindowsNext/Source/Core/media_timeline_image_sync.hpp and media_timeline_subtitle_sync.hpp and their matching WindowsNext/Tests files for Codex. Codex runs existing build checks without editing workflows. Gemini's persistence scope stays separate.

Before switching scope, compare published branches and record the proposed file handoff. Keep main unchanged pending review.
