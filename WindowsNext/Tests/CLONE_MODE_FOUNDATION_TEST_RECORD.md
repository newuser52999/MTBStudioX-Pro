# Clone Mode foundation — local test record — 2026-12-15

## Implemented
- `WindowsNext/Source/Core/clone_workspace.hpp`: C++20 Core coordinator for the Universal Clone Mode workflow.
- `WindowsNext/Tests/clone_workspace_test.cpp`: focused regression coverage.

## Supported configuration
- Processing modes: Local / No AI, Local AI, Online AI, Hybrid AI, Manual.
- Local AI requires an available local model.
- Hybrid AI requires a local model and explicit online approval.
- Online AI requires explicit online approval.
- Whole-project selection expands to all 12 approved categories: code, 3D models, stages, movements, textures, voices, GUI, game mechanics, sounds, movies, lighting and physics.
- Partial selection is deduplicated.
- Prompt length is bounded to 16 KiB.
- Imported sources must be explicitly marked user-authorised and have unique IDs.
- Workspace transitions are explicit: import -> analyse -> plan -> transform -> validate -> complete/fail.
- Temporary source cleanup is eligible only after successful validation and preservation of required notices.
- Original-file deletion is deliberately not exposed by this Core module. Originals remain preserved; destructive deletion requires a separate future UI/confirmation workflow.
- Project metadata defaults to native `.mtb` format. Required third-party notices are not stripped.

## Local verification
Compiler: GCC 14.2.0, Linux.

Command:
```sh
g++ -std=c++20 -O2 -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror clone_workspace_test.cpp -o clone_workspace_test
./clone_workspace_test
```

Result: compilation completed with zero diagnostics; test executable exited 0.

Coverage: whole-project 12-category expansion; Local AI configuration; authorised source import; rejection of unauthorised sources; valid workflow transitions; cleanup eligibility only after validation; original-file preservation; MTB metadata defaults; required-notice preservation gate; online approval gate; partial selection deduplication; manual mode; validation failure; missing prompt; missing local model.

## Integration status / limitations
- This is a Core workflow coordinator, not a completed cloning engine. It does not yet import/decode arbitrary game archives, analyse code/media, generate replacement assets, call AI models, build a game or physically delete temporary files. Those are subsequent adapters.
- The test is a local standalone GCC 14.2.0 run. It has not been registered in CMake or run with MSVC/CTest.
- CMake, CI and GUI remain Claude-owned and were not changed.
- No PR merge requested.
