# FPS Engine: local/remote roster and viewport layout (2026-12-16)

Independent Core module based on ac29402fc8f2a5c092c55ddd17db0beb33529528. Exact path absent on integrated and Claude refs. Owner-approved optional offline local, online and online plus split-screen campaigns and versus.

## Delivered
Bounded host-authorized roster with unique player IDs, device/seat occupancy, configurable local and total session limits, optional remote participation, reserved disconnected identity, exact-match reconnect, explicit leave. Caller provides authenticated device/player identity; matching IDs are not security. Caps chosen for Core are at most four local and sixteen session slots, not validated platform maxima. These are configurable limits within the Core, not a claim of supported concurrent player counts in a live game.
Integer viewport tiling for connected local participants only: one full view, two stacked/side-by-side, three two-above/one-below, four grid, stable order by seat, exact odd pixel coverage. Remote participants have no local viewport. Invalid dimensions/layout leave output unchanged.
No device input binding, actual viewport rendering, network transport, authentication, reconnect protocol, player-world restoration or audio mix implementation.

## Local verification
GCC 14.2.0 Linux strict C++17 and C++20 -O2 -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror builds and executions exit 0. C++20 ASan/UBSan -g -O1 -fsanitize=address,undefined -fno-omit-frame-pointer with same warnings exit 0 (ASAN_OPTIONS=detect_leaks=0; leaks disabled). 20,000 layout cases (1–4 local players, 50 widths x 50 heights, 2 orientations) check coverage, overlap, IDs and dimensions plus focused identity, remote exclusion, offline policy, caps, odd pixels, disconnect/reconnect and reflow. 
Reproduce: g++ -std=c++20 -O2 -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror WindowsNext/Tests/fps_split_screen_roster_test.cpp -o /tmp/mtb_fps_split_test && /tmp/mtb_fps_split_test

## Claude handoff
Register test in CMake. Connect host authoritative network/player roster and authenticated join/reconnect, per-player input, cameras, HUD, world/player state, shared campaign/checkpoint foundation #53, rendering scissor/viewport and per-platform performance budget. Native PC/Steam/Xbox testing pending. Protect existing four engines and edition/installer boundaries. No existing source, AppShell, Editor, CMake, CI, registry, packaging or main changes. Not a playable multiplayer implementation.
