# FPS Engine — controller foundation (2026-12-16)

Owner-approved fifth specialist engine, public name FPS Engine; both MTBStudioX editions. Issue #14 records approval. Base: ac29402fc8f2a5c092c55ddd17db0beb33529528 (codex/windows-integrated). Reviewed main 4ad00d56b3b1fd27bcfd1a59c64bf75666444a2e, Claude 04db438b364d994148d30ea4830b24c9a0c1a9bc, work/four-engine-completion 60904d705c24c9dbe3b264d6c4890170bb99d8be. No existing fps_player_controller.hpp found on these integration/Claude/four-engine revisions.

## Delivered
- Small dependency-free Core controller produces camera-relative horizontal velocity intent with diagonal normalization and analog magnitude preservation, configurable walking/sprint speeds, per-update mouse deltas, per-second stick rates, bounded yaw/pitch, jump-edge intent, and first/third-person camera pose from provider-owned player foot position.
- Validation rejects invalid tuning, modes, nonfinite input and invalid time intervals without mutating output/state.
- Uses +Y up and +Z forward at yaw zero; renderer and physics adapters must explicitly convert coordinate conventions where needed. Third-person position is an ideal unoccluded position, not a solved camera collision.
- No new engine registry/serialized IDs, dependency, renderer or physics ownership changes. This is a controller foundation, not a playable FPS engine.

## Local verification
GCC 14.2.0 Linux. C++17 and C++20 compiled with -O2 -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror; both executables exited 0. Also C++20 -g -O1 -fsanitize=address,undefined -fno-omit-frame-pointer with same warnings; exit 0, ASAN_OPTIONS=detect_leaks=0 (leak checks not performed). Test uses explicit failure exits, not NDEBUG-sensitive assertions. 32,193 direction sweep cases plus movement, camera, validation and edge cases.

Reproduce from repository root:
```sh
g++ -std=c++20 -O2 -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror WindowsNext/Tests/fps_player_controller_test.cpp -o /tmp/mtb_fps_controller_test
/tmp/mtb_fps_controller_test
```

Windows/MSVC, CMake/CTest, actual gamepad/mouse, rendering, collision, jumping and export execution not tested.

## Claude integration
1. Reconcile current branches; register focused test using existing CMake convention. Do not change previous persisted engine IDs. Audit registry, HybridInputRouter switch, save/load, project setup, audio engine IDs and hard-coded engine bounds (HybridEngine audio binding currently checks >4) before adding FPS. No registry or protected files altered in this PR.
2. Map shared PlayerActions movement/look axes, with correct axis signs, plus device mouse deltas. Apply configured deadzones/bindings in host; do not double-scale mouse deltas. Clear held jump state appropriately when switching sessions and reconnecting.
3. Route MotionIntent to a 3D MTBX provider adapter and read resolved foot position. The current stage PhysicsBridge exposes only x/y body state; do not pretend it resolves 3D. Provider decides grounded/jump/collision. Controller does not move the player itself.
4. Convert CameraIntent to actual view/projection; collision-aware third-person camera and input routing need real hardware verification.
5. Later integrate original game mechanics, project persistence, Blueprint, assets, audio, configurable modes and MTB Universal Export. Verify PC first, then applicable Steam and Xbox targets. Preserve current four engines.
