# Unwired module status

Headers in `Source/` that the application (`Source/AppShell/main.cpp` and the
headers it includes) does not use yet. Each one still compiles and runs in its
own test in the full Windows suite. **Do not delete one without checking this
table and asking its owner.** Claude keeps this list on
`claude-physics-development`; update the row when you wire a module.

Last checked: 2026-12-19 (Claude, graphics rows from `f11f0ce`; others from `cbabba6`).

| Module (`Source/...`) | Status | What wiring needs |
| --- | --- | --- |
| `Core/button_gestures.hpp` | **Wired** in `0aaf5ae` | Play windows close on Esc or a held pad Back, through `play_input::ExitGesture`. |
| `Core/sprite_facing.hpp` | **Wired** in `a67564d` | Fighting preview turns fighters through `face_toward`. |
| `Core/input_mapping.hpp` | Superseded for now | `Core/play_input_map.hpp` maps keyboard and pad for both play windows. Keep for a future key-rebinding screen: its `Mapping::bind` is the only rebindable keyboard map. |
| `Core/parallax_camera.hpp` | Not usable as is | Its `zoom_at` assumes `screen = (world - x) * zoom`, but `Core/parallax_rig.hpp` projects `pivot + zoom * (offset - camera * depth - pivot)`. Stage editor zoom now keeps the view centre fixed through that pivot (2026-12-14), so this header is not needed for it. |
| `Core/dialogue_track.hpp` | **Wired** (Claude, 2026-12-14) | Saved with the project from file version 8 (`HybridProjectSession::dialogue()`), edited in the Text and dialogue panel through `AppShell/dialogue_edit.hpp`; lines under the playhead show with the timeline subtitles. `voice_asset_id` is kept but not yet set from the UI (waits for a Voice Generator provider). |
| `Core/speech_generation_service.hpp` | Being wired | Provider boundary. Owner's rule: free providers only (see `docs/VOICE_PROVIDERS.md`); the online slot stays unused. First provider: Windows built-in voices. |
| `Core/stage_camera_transition.hpp` | Awaiting a feature | Pairs `stage_transition.hpp` (used by `stage_play.hpp`) with a 3D `survival::CameraPose` move. The platformer play window is 2D with `AppShell/play_camera.hpp`, so this fits a 3D survival or cinematic mode, not the current windows. |
| `Core/platformer_controller.hpp` | Superseded | `Core/stage_play.hpp` uses `platformer_physics_character.hpp` with the `PhysicsBridge` basic provider. Keep as the plain AABB reference implementation. |
| `Core/survival_physics_character.hpp` | **Wired** in `59927e5` | Survival Horror play moves through the MTBX physics bridge (provider MTBX1) via the new `Core/survival_bridge_motion.hpp`. If the bridge refuses a step, that step finishes on the built-in motion. |
| `Core/fighting_physics_runtime.hpp` | **Wired** (fighting knockback commit) | The fighting preview's hit knockback runs on the MTBX physics bridge through the new `Core/fighting_knockback.hpp`, with a new `place()` added to the adapter. Walking stays with `fighting_movement.hpp`, and `MatchRuntime` still decides hits and health. |
| `Core/sim_make_runtime.hpp` | Awaiting a feature | SIM MAKE frame root (city, transit, treasury). There is no SIM MAKE window yet. |
| `Core/lsr_render_features.hpp`, `Core/lsr_path_reference.hpp` | Awaiting a feature | MTB LSR capability contract and a CPU path-tracing reference. No LSR render mode is exposed in the UI yet. |
| `Core/libvlc_playback_provider.hpp` | Optional, not built in | libVLC playback provider for `media_playback_router.hpp`. It needs libVLC, which the build doesn't bundle. No test. |
| `Core/windows_video_preview.hpp`, `Core/windows_timeline_video_sink.hpp` | Alternative path, Codex | Asynchronous video worker. The app uses the synchronous `WindowsTimelineMediaSource`, and the checklist says not to run both for one video. Switch only if long seeks freeze the window on real hardware. |
| `Core/mtb_fsr_provider.hpp/.cpp` (MTB LSR Pro), `Core/mtb_quality_governor.hpp`, `Core/mtb_hardware_quality.hpp`, `Core/mtb_raytracing_capabilities.hpp` | **Wired** (policy and reporting) in `f11f0ce`, `claude-integration/graphics-reconcile-20261219` | Through `Core/mtb_graphics_quality_session.hpp`: one governor update per presented preview frame, adapter facts from `Core/dx12_adapter_facts.hpp`, LSR Pro via `CpuRgba8Bridge`, status line in the performance panel. Still to do: apply the plan's render size to a scaled render path; FidelityFX SDK binding (no SDK in the repo, so the active upscaler is the LSR CPU path and FSR is never reported). |
| `Core/lsr_path_bvh.hpp`, `Core/lsr_path_bsdf.hpp` (with `Core/lsr_path_reference.hpp`) | **Tested CPU reference**, not wired (20 Dec 2026) | BVH, dielectric/TIR, GGX/Smith and MIS baselines for repairing the Gemini path-tracing drafts by component; see `docs/PATH_TRACING_COMPONENTS.md`. No renderer draws with them yet. |
| `Core/mtb_uma_memory_manager.hpp` | Awaiting wiring | Built in `mtb_accelerators` and tested on its own. Wire with the fence-safe resource retirement work; reuse it, no second ledger. |
| `Core/clone_permission_guard.hpp`, `Core/clone_project_analyzer.hpp`, `Core/clone_licence_notices.hpp` | **Repaired and tested** (`ebdd270`) | `clone_project_analyzer_test` (72 checks). Not yet called by the app's Clone window. |
| `Core/clone_working_file_store.hpp` | **Repaired** (2026-12-19) | Link-safe, exclusive, no-replace staging; see BUILD_CHECKLIST "Integration pass — 19 Dec 2026". Verified on Linux (ASan/UBSan/TSan) and Windows CI (full regression 50481784336, NTFS junction case in smoke 50481013926). |
