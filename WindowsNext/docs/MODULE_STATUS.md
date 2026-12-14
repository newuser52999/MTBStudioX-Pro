# Unwired module status

Headers in `Source/` that the application (`Source/AppShell/main.cpp` and the
headers it includes) does not use yet. Each one still compiles and runs in its
own test in the full Windows suite. **Do not delete one without checking this
table and asking its owner.** Claude keeps this list on
`claude-physics-development`; update the row when you wire a module.

Last checked: 2026-12-14 (Claude, from `cbabba6`).

| Module (`Source/...`) | Status | What wiring needs |
| --- | --- | --- |
| `Core/button_gestures.hpp` | **Wired** in `0aaf5ae` | Play windows close on Esc or a held pad Back, through `play_input::ExitGesture`. |
| `Core/sprite_facing.hpp` | **Wired** in `a67564d` | Fighting preview turns fighters through `face_toward`. |
| `Core/input_mapping.hpp` | Superseded for now | `Core/play_input_map.hpp` maps keyboard and pad for both play windows. Keep for a future key-rebinding screen: its `Mapping::bind` is the only rebindable keyboard map. |
| `Core/parallax_camera.hpp` | Not usable as is | Its `zoom_at` assumes `screen = (world - x) * zoom`, but `Core/parallax_rig.hpp` projects `pivot + zoom * (offset - camera * depth - pivot)`. Stage editor zoom now keeps the view centre fixed through that pivot (2026-12-14), so this header is not needed for it. |
| `Core/dialogue_track.hpp` | **Wired** (Claude, 2026-12-14) | Saved with the project from file version 8 (`HybridProjectSession::dialogue()`), edited in the Text and dialogue panel through `AppShell/dialogue_edit.hpp`; lines under the playhead show with the timeline subtitles. `voice_asset_id` is kept but not yet set from the UI (waits for a Voice Generator provider). |
| `Core/speech_generation_service.hpp` | Awaiting a feature | Provider boundary for local or online speech, with approval required before anything goes online. No provider is bundled, so this is the Voice Generator's entry point once one is chosen. |
| `Core/stage_camera_transition.hpp` | Awaiting a feature | Pairs `stage_transition.hpp` (used by `stage_play.hpp`) with a 3D `survival::CameraPose` move. The platformer play window is 2D with `AppShell/play_camera.hpp`, so this fits a 3D survival or cinematic mode, not the current windows. |
| `Core/platformer_controller.hpp` | Superseded | `Core/stage_play.hpp` uses `platformer_physics_character.hpp` with the `PhysicsBridge` basic provider. Keep as the plain AABB reference implementation. |
| `Core/survival_physics_character.hpp` | **Wired** in `59927e5` | Survival Horror play moves through the MTBX physics bridge (provider MTBX1) via the new `Core/survival_bridge_motion.hpp`. If the bridge refuses a step, that step finishes on the built-in motion. |
| `Core/fighting_physics_runtime.hpp` | **Wired** (fighting knockback commit) | The fighting preview's hit knockback runs on the MTBX physics bridge through the new `Core/fighting_knockback.hpp`, with a new `place()` added to the adapter. Walking stays with `fighting_movement.hpp`, and `MatchRuntime` still decides hits and health. |
| `Core/sim_make_runtime.hpp` | Awaiting a feature | SIM MAKE frame root (city, transit, treasury). There is no SIM MAKE window yet. |
| `Core/lsr_render_features.hpp`, `Core/lsr_path_reference.hpp` | Awaiting a feature | MTB LSR capability contract and a CPU path-tracing reference. No LSR render mode is exposed in the UI yet. |
| `Core/dx12_runtime.hpp` | Awaiting a feature | Engine-services wrapper for DX12. The app drives DX12 through `dx12_*` viewport classes directly. No test. |
| `Core/libvlc_playback_provider.hpp` | Optional, not built in | libVLC playback provider for `media_playback_router.hpp`. It needs libVLC, which the build doesn't bundle. No test. |
| `Core/windows_video_preview.hpp`, `Core/windows_timeline_video_sink.hpp` | Alternative path, Codex | Asynchronous video worker. The app uses the synchronous `WindowsTimelineMediaSource`, and the checklist says not to run both for one video. Switch only if long seeks freeze the window on real hardware. |
