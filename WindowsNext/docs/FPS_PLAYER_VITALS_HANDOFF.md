# FPS Engine: player vitals (2026-12-16)

Independent small Core change based on ac29402fc8f2a5c092c55ddd17db0beb33529528 (codex/windows-integrated). Does not depend on stacked controller PRs #47–49; reviewed current refs for exact path conflicts.

## Delivered
- Configurable abstract game health, optional shield, shield-first hit allocation, shield recharge delay and rate, heal/shield pickups bounded to maxima, elimination, optional respawn delay and spawn protection.
- Explicit new-match configuration, millisecond simulation clock (0–1000 ms per call), explicit host-triggered respawn only after delay. No hidden timer, world movement, spawn-selection, combat raycasting, animation, health HUD or networking. Rules may disable shield charge, shields or respawn entirely; default is 100 health/no shield, respawn after 3000 ms. Defaults are illustrative original game values, not copied game settings. Invalid inputs leave state unchanged.
- Host determines game rules, event order, valid spawn locations, authoritative network state and damage sources. Configure at new-match boundary only. Shield recharge uses only elapsed time after delay; protection ignores hits without resetting recharge; respawn restores both maxima and protection. No automatic resurrection on pickups.

## Verification
Linux GCC 14.2.0: C++17 and C++20 strict -O2 -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror builds and test runs exit 0. C++20 ASan/UBSan -g -O1 -fsanitize=address,undefined -fno-omit-frame-pointer with same warnings exit 0 using ASAN_OPTIONS=detect_leaks=0 (leaks not checked). 8,160 sweep cases across shield capacities and hit amounts plus health-only, shield overflow, recharge boundary, immunity, pickups, elimination, respawn, single-life, invalid input and split tick checks.
Reproduce: g++ -std=c++20 -O2 -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror WindowsNext/Tests/fps_player_vitals_test.cpp -o /tmp/mtb_fps_vitals_test && /tmp/mtb_fps_vitals_test

## Claude handoff
Register test via existing CMake convention (Claude-owned). Connect match runtime, game-owned damage sources and HUD, profile/edition configuration, saved match state if required, and respawn/world placement logic. Run Windows MSVC/CTest and playable tests. No existing Core source, AppShell, Editor, CMake, CI, packaging, registry, main, or other branches changed. Not a playable FPS engine.
