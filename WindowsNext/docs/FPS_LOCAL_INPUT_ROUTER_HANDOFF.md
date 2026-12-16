# Refresh 5 — FPS module 14: local input routing

## Integration provenance

- Starting session checkpoint stack: PR #59, a5ae4b21ac8a02dcac9bab48a648a435fdfb3e1c.
- Controller/movement/camera/profile stack: PRs #47–49, ab8b6bb920a6e3fffd38d20bf396ec54885c283d.
- Split-screen roster: PR #54, 1f15fa1d52f524c942828fba25afb1e71492e0f3.
- Common base: ac29402fc8f2a5c092c55ddd17db0beb33529528.
- Integration commit: ba67bb4d2cbb60137468e20ecd61d828fd48b3e4 (three parents, exactly 13 disjoint additions relative to #59, all original blobs fetched back and verified byte-for-byte).
- #52 NPC is independent and deliberately remains outside this stack. No protected files, existing engine files, main, packaging, CMake, CI, or AppShell changes.

## API and host contracts

- Extend SplitScreenRoster with connected_local_at(seat) and local_revision(); successful local membership changes and new-session configure increment the revision, remote-only changes do not. Reject revision exhaustion.
- LocalInputRouter::configure atomically validates 0–4 device mappings, unique logical device and local seat, explicit player identity, axis selection/inversion/dead zone, sprint/jump button assignment and optional mouse deltas. Source device IDs are assigned by the native input host, not by network clients.
- LocalInputRouter::route consumes one complete frame of currently sampled raw inputs. It rejects malformed, duplicate, unknown, stale-revision or replayed frames with empty output. No cached input is reused. Accepted frames return connected local players in seat order, including explicit neutral Missing/Unbound states. Local membership revision changes require a new configuration; remote membership changes do not.
- Keep the router and roster on one serialized session-owning thread and use the same roster instance; on device unplug/rebind, roster replacement, local join/disconnect/reconnect or focus changes, invalidate bindings and configure a strictly newer host revision. Stamp fresh samples only after configuration. Do not restamp buffered events. Use per-frame, not cumulative mouse deltas.
- The host collects digital key and gamepad state into normalized logical axes and button bits. Native keyboard scan-code remapping, controller enumeration, keyboard/mouse pairing, input focus, key release/debounce and device-loss notifications are not implemented here.
- Feed only Ready entries to their matching ControllerState/advance_player; never route by output index alone, reuse previous input, or dispatch failed frames. Host decides neutral/pause policy for Missing/Unbound and suppresses held jump until release after reconnect/focus loss. For online games, authenticated remote input and host authoritative simulation remain separate paths.
- Renderer continues to use the roster viewport layout. This is a shared local input boundary for campaign and Versus, not a game mode, engine registry or playable platform integration.

## Local verification — GCC 14.2.0 Linux

Exact dependencies were fetched by SHA and validated with git hash-object against the remote blobs; existing atomic_file.hpp was fetched unchanged from #59. All 13 focused FPS suites compiled and exited 0 under both C++17 and C++20 (26 executions):
fps_camera_clearance_test, fps_campaign_checkpoint_codec_test, fps_campaign_checkpoint_file_test, fps_campaign_progress_test, fps_equipment_inventory_test, fps_local_input_router_test, fps_movement_provider_test, fps_player_checkpoint_file_test, fps_player_checkpoint_test, fps_player_controller_test, fps_player_vitals_test, fps_session_checkpoint_file_test, fps_split_screen_roster_test.

Compile flags: -O2 -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror -pthread.
C++20 ASan/UBSan: fps_local_input_router_test, fps_split_screen_roster_test and fps_session_checkpoint_file_test compiled and exited 0 with -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -no-pie; ASAN_OPTIONS=detect_leaks=0, UBSAN_OPTIONS=halt_on_error=1.
New focused test covers remote separation, rejected configuration, missing/duplicate/stale/invalid raw frames, local membership invalidation, explicit neutral output, distinct ControllerState updates, and 10,000 four-player isolation frames (40,000 player routes).

Claude/draft integration: register the new focused source exactly once in WindowsNext CMake/CTest; run MSVC x64 and actual input/controller/viewport tests with keyboard+mouse and 1–4 pads according to platform support. Retain previous FPS tests. At module start no PR-triggered GitHub Actions runs or combined commit statuses were returned for #47/#54/#59; no Windows/console, network, playable build, edition, Studio ReCreate or Universal Export claim. Separate future work: reconcile runtime checkpoint position and controller state, safe world-state persistence, synchronized shared media event coordination, platform input adapters, engine registry/export and playable integration.
