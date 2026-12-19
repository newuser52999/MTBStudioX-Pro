# FPS Engine: camera clearance and editable movement presets (2026-12-16)

Stacked on PR #48 (base cd16506f5596d5780ff1a51ca84da6cb096ca9fe); #47/#48 both open. Exact controller/movement headers fetched at this base. No existing headers or protected files modified.

## Delivered
- Third-person ideal camera is shortened using an injected read-only sphere-sweep query with contact fraction and configurable clearance margin; rejects overlapping initial volume, absent/invalid results and exceptions, rather than blindly placing a third-person camera through an obstacle.
- First-person eye placement belongs to the character provider. Zero third-person offset has no sweep. Provider must exclude player's own body, enforce sphere sweep semantics in the actual world, and supply consistent collision data; no native MTBX query implemented.
- `advance_player_with_camera` composes the movement provider and camera query transactionally. A failed query does not consume input or publish body/camera state. Both providers must be read-only; callbacks' external side effects cannot be undone. The existing PlayerFrame.ideal_camera field is retained for compatibility and contains the clearance-adjusted pose when using this wrapper.
- Original optional movement presets Retro Arena (6/8 speed, 90 FOV), Sci-Fi Action (4.5/7, 80), Modern Action (3.5/6.5, 75). These are chosen illustrative defaults, editable by developer, not measurements or recreations of existing games. No levels, game art, combat mechanics, template serialization or UI implemented.

## Local verification
GCC 14.2.0 Linux; C++17 and C++20 strict -O2 -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror compiled and executed with exit 0. C++20 ASan/UBSan -g -O1 -fsanitize=address,undefined -fno-omit-frame-pointer also exited 0 with ASAN_OPTIONS=detect_leaks=0 (leak checking disabled). Test verifies 1,313 angle/fraction cases, full/partial/near-zero clearance, rotated/pitched cameras, invalid bounds/overlap/missing/throwing queries, first-person/zero-distance bypass, state preservation and retry, distinct valid customizable presets.

Reproduce: g++ -std=c++20 -O2 -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror WindowsNext/Tests/fps_camera_clearance_test.cpp -o /tmp/mtb_fps_camera_test && /tmp/mtb_fps_camera_test

## Handoff
Register focused test (Claude-owned CMake) after #47/#48 reconciliation; connect real 3D capsule and sphere-sweep provider, then verify Windows first/third-person view and occlusion. Presets should be selected and edited per project; do not persist display names as IDs. Actual MTBX, native runtime, UI, Windows and export tests pending. No AppShell, Editor, CMake, CI, packaging, engine registry, or main edits.
