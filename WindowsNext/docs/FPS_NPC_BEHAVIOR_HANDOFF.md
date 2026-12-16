# FPS Engine: abstract NPC behavior (2026-12-16)

Independent Core module based on ac29402fc8f2a5c092c55ddd17db0beb33529528. Exact path absent on integrated and Claude branches at check. No reliance on FPS drafts #47–51.

## Scope
Game-only deterministic state selection for idle, patrol, disabled, investigate and engage. Host supplies currently observed actor ID, one-shot interest marker ID, patrol route and arrival notification. Current observation supersedes prior goals; last-seen investigation is bounded by configurable millisecond timer and must use an immutable last-observed position, never a hidden actor's live position. Arrived or expired investigations fall back to routine, disabled clears memory. No perception implementation, actual navigation/pathfinding, combat actions, animation or real-world sensing. Directives do not move characters or execute anything; host interprets them. Timers are original illustrative defaults, not replica content. New events take full duration at simulation boundary, only continuing investigation ages.

## Local verification
GCC 14.2.0 Linux: C++17/C++20 strict -O2 -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror compiled and executed exit 0. C++20 ASan/UBSan -g -O1 -fsanitize=address,undefined -fno-omit-frame-pointer with same warnings exit 0 using ASAN_OPTIONS=detect_leaks=0 (leak checking disabled). 10,000 deterministic mixed observation updates with goal/mode/timer invariants plus focused patrol, investigation expiry, priorities, loss/reacquisition, disabled, invalid timestep and rule rejection checks.
Reproduce: g++ -std=c++20 -O2 -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror WindowsNext/Tests/fps_npc_behavior_test.cpp -o /tmp/mtb_fps_npc_test && /tmp/mtb_fps_npc_test

## Claude handoff
Register focused test in existing CMake convention. Connect project-local fictional NPC metadata and host perception/navigation providers. Validate IDs/route/assets and preserve last-seen snapshots; implement world movement and animation independently via MTBX and shared animation systems. Real AI navigation, Windows, runtime and export verification pending. Studio ReCreate FPS destination and prompt workflow separately recorded in issue #14. No AppShell, Editor, CMake, CI, packaging, registry, main or existing source files changed.
