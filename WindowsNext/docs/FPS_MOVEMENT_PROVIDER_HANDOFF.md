# FPS Engine — movement-provider bridge (2026-12-16)
Owner-approved fifth engine, follow-up to draft PR #47. Base 112f75283d829830a5925d2f0db61d39677fd0a0; controller header fetched at that revision. Current codex/windows-integrated was ac29402fc8f2a5c092c55ddd17db0beb33529528 when checked; #47 remains open draft.

## Scope
New `fps_movement_provider.hpp`: capsule shape and 3D body state, query-only provider callback contract, transactional orchestration of controller intent, provider-resolved body and camera intent. Provider owns collision, gravity, floor/contact logic and jump acceptance. Missing provider, invalid input, exceptions and nonfinite results reject the frame without changing controller state, player body or output; no collision-free fallback. Providers must not mutate or step the world during query; external callback side effects cannot be rolled back. Host publishes the resolved body separately. No live MTBX adapter or solver included.

## Verification
GCC 14.2.0 Linux, strict C++17 and C++20 with -O2 -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror: compiler exited 0 and tests exited 0 in both. C++20 ASan/UBSan build and test exited 0 with ASAN_OPTIONS=detect_leaks=0; leak checks disabled. Focused test uses an injected floor/wall test double (not real 3D physics), tests resolved camera position, provider-owned wall response, jump edge and airborne rejection, landing, ideal third-person camera, null/throw/nonfinite provider failures, no provider, invalid timing/capsule/eye height, and retry after failure. Explicit checks remain active in Release.
Reproduce: g++ -std=c++20 -O2 -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror WindowsNext/Tests/fps_movement_provider_test.cpp -o /tmp/mtb_fps_movement_provider_test && /tmp/mtb_fps_movement_provider_test

## Integration
Stacked on PR #47; review that first. Real 3D MTBX world/capsule adapter must implement the query-only contract or use a separately designed prepare/commit adapter respecting provider ownership and once-per-world-step simulation. Do not wire the existing 2D stage bridge as 3D. Register focused test in Claude-owned CMake; then verify native Windows input, runtime collision and camera, including third-person obstruction. No existing AppShell, Editor, CMake, CI, packaging, engine registry or main changed. No Windows build or playable FPS engine claimed.
