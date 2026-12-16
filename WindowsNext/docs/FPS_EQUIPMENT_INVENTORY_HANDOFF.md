# FPS Engine: equipment and abstract resource inventory (2026-12-16)

Independent Core change on ac29402fc8f2a5c092c55ddd17db0beb33529528 (codex/windows-integrated); checked exact path on current integration, Claude and four-engine revisions. No dependency on FPS PRs #47–50.

## Delivered
Fixed eight-slot game-item inventory with unique nonzero IDs, occupied-slot protection, deterministic selection fallback, validated unlimited/limited abstract resource modes, capped per-item loaded and reserve counts, atomic consumption (no partial use on insufficient resource), bounded supply pickups and conservative replenish transfer. All values/IDs are developer-defined fictional gameplay data. No real weapon specifications, projectile simulation, reload timing, combat, animation, inventory UI or native asset integration. No shared ammo pool; reserve is per item. One instance per ID; game host must map the IDs to its project-owned definitions. Inventory snapshots returned by value.

## Local verification
GCC 14.2.0 Linux: C++17 and C++20 strict -O2 -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror builds and test runs exit 0. C++20 ASan/UBSan -g -O1 -fsanitize=address,undefined -fno-omit-frame-pointer with same warnings exit 0 using ASAN_OPTIONS=detect_leaks=0 (leak checks disabled). 7,865 capacity/loaded/reserve/use sweep cases plus ID validation, slot limits, selection, bounded pickup and removal tests; explicit checks stay active in Release.
Reproduce: g++ -std=c++20 -O2 -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror WindowsNext/Tests/fps_equipment_inventory_test.cpp -o /tmp/mtb_fps_equipment_test && /tmp/mtb_fps_equipment_test

## Handoff
Register focused test via Claude-owned CMake. Connect fictional item definitions to project AssetDatabase, configurable loadout UI and input, authoritative match actions, game timing/animation, inventory persistence if required and HUD. Host validates the game action before consuming resources; finish recharge/replenish timing in the host rather than this inventory. Validate Windows MSVC/CTest and playable runtime. Existing files, AppShell, Editor, CMake, CI, packaging, engine registry and main untouched. Native Windows and gameplay integration unverified.
