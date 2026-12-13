# Parallel development coordination

## PC browser — windows-build-fix
Own WindowsNext/Source/AppShell/main.cpp, WindowsNext/CMakeLists.txt, presets and Windows CI/build fixes. Coordinate before editing Core files assigned elsewhere.

## Phone — module-integration
Own small Core modules, focused tests and integration providers. Do not edit main.cpp, shared CMake files or CI workflows without handoff to PC. Record required application/CMake wiring in branch notes for PC integration.

## Shared rules
Refresh main and assigned branch before work. Inspect existing work/four-engine-completion changes before touching overlapping modules. Preserve newer work. Commit small changes on assigned branch only; use reviewed pull requests and build checks before merging. Record tests actually run and remaining blockers. Do not assume the other chat is aware of changes until it reads GitHub. Existing scheduled work must also respect branch ownership before editing. No direct source changes on main during parallel work.
