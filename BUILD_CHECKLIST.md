# Windows build checklist

## Integration pass — 26 Dec 2026, 05:05 Perth (Claude, `claude-integration/graphics-reconcile-20261219`)

- [x] Stage 15 (`6f90e5d`): `claude-physics-development` `30b58dc` merged (5 commits: survival embedded-body escape, Blueprint graph validation index, fighting match soak, platformer fractional walls, project-relative stage bridge). Conflicts: `blueprint-cxx20.yml` and `windows-smoke.yml` kept this branch's generic Blueprint suite loop and `mtb_all_tests` build (both pick up the new tests); CMake Blueprint foreach is the union; this checklist keeps both entries.
- [x] Character preview HDR mode (`8c211b9`, test fixed in `85b783d`): `CharacterPreview::start_hdr` builds the RGBA16F sprite pipeline and a `Dx12HdrSceneFrame`; `frame`/`stage_frame` then go through `present_sprites_hdr` into a 10-bit viewport, empty batches encode the scene background, and the scene frame follows the back buffer after a resize (each viewport frame waits for the GPU). SDR mode unchanged. New `dx12_character_preview_hdr_test` (WARP): starts and refusals, stage/character frames with and without sprites, two resizes, settings update, 8-bit viewport and SDR preview refused (viewports stay usable), texture removal, reset and SDR restart, 0 debug-layer errors. Not in the app yet. Known: `add_texture`/`remove_texture` still present one plain cleared frame, which on a PQ chain is near black.
- [x] HDR preview switch (`a96fa9b`): new portable `Core/hdr_preview_switch.hpp` decides the next step from the user's opt-in and queried facts: keep 8-bit, rebuild 10-bit to ask for PQ (only when the display is in HDR mode), start/update/keep HDR10, or back to 8-bit; a refusal or failed start is not retried until the display facts or the opt-in change (no rebuild loop). New `hdr_preview_switch_test`: 240 checks incl. every combination of opt-in, colour space, query and PQ support; 7/7 mutants killed. Not called by the app yet.
- [x] Linux: Release `MTB_FULL_TEST_SUITE=ON` (Ubuntu 24.04, GCC 13.3, CPU only) **416/416**; `hdr_preview_switch_test` also under ASan/UBSan with `-Wconversion -Wshadow -Werror`.
- [x] Windows CI (MSVC, CI runner, WARP, **not AMD hardware**, no HDR display):
  - on `6f90e5d` (merge): full regression [51841025748](https://github.com/newuser52999/MTBStudioX-Pro/actions/runs/51841025748) (`publish=false`) **443/443**; smoke [51841005470](https://github.com/newuser52999/MTBStudioX-Pro/actions/runs/51841005470) **337/337** (1 skipped: runtime isolation) with `MTB_TEST_NTFS_JUNCTION=1`, `clone_working_file_store_safety_test` passed; Qt editor 51841029933, fast build 51841027748, FidelityFX SDK binding 51841005502 and Blueprint C++20 51841075599 success.
  - on `a96fa9b`: full regression 51843349235 **444/445** — `dx12_character_preview_hdr_test` step 63 failed (a test defect: the SDR preview was asked to draw a texture only the HDR preview held, and correctly refused); smoke 51843350788 337/337, Qt editor 51843501753, fast build 51843351330, FidelityFX 51843350823 success.
  - on `85b783d` (fix): full regression [51845690668](https://github.com/newuser52999/MTBStudioX-Pro/actions/runs/51845690668) **445/445**, including `dx12_character_preview_hdr_test` and `hdr_preview_switch_test`; smoke [51845692527](https://github.com/newuser52999/MTBStudioX-Pro/actions/runs/51845692527) **337/337** (1 skipped) with the NTFS junction case.
- [ ] Still open: app wiring of the opt-in HDR preview (a persisted preference and control, the viewport rebuilt 10-bit only in character/stage mode because the image preview pipelines are 8-bit, `apply_color_space` on `StartHdr10`, status from `HdrPreviewSwitch`); scaled render path at the governor's render size; DXR BLAS/TLAS/SBT; GPU temporal pass; any Radeon 890M or HDR-display run.

## Integration pass — 25 Dec 2026, 23:55 Perth (Claude, `claude-integration/graphics-reconcile-20261219`)

- [x] Stage 14 (`b06ffc7`): `claude-physics-development` `2597dc8` merged (6 Blueprint Studio commits: Core edit history, copy/paste, node search, multi-node selection, pin watch). Conflicts in `Editor/blueprint_studio.cpp/.hpp`: both sides had added undo/redo and duplicate. Kept the physics side's Core `BlueprintEditHistory`, clipboard, selection, find and watch, and this branch's shared AppShell node library, graph tabs, palette search, C++ generation and native build. Each tab keeps its own edit history (restored only when the file still matches what the tab showed). Undo/Redo stay claimed by the canvas through `ShortcutOverride`, so they do not collide with the main window's project Undo/Redo; the physics side's workspace `QShortcut`s for Undo/Redo were not taken (they would be ambiguous with it). `CMakeLists.txt`: union of the Blueprint test lists; `blueprint-cxx20.yml`/`windows-smoke.yml`: kept this branch's generic suite loop and `mtb_all_tests`.
- [x] Editor self-test (`760cdf7`) gains Ctrl+D and Ctrl+Z sent to the canvas (the `ShortcutOverride` claim, a duplicate, an undo).
- [x] Linux: Release `MTB_FULL_TEST_SUITE=ON` (Ubuntu 24.04, GCC 13.3, CPU only) **410/410** after stage 14. The Qt editor also built on Linux (Qt 6.4.2) and its whole `--self-test` passed offscreen, including every Blueprint item and the g++ native build.
- [x] HDR sprite frame (`caa9e4b`): `Dx12SpritePipeline` built for R16G16B16A16_FLOAT decodes sRGB texels to linear light (IEEE-strict pixel shader); back-buffer pipelines unchanged. `sprite_handles()` checks a batch without recording. New `Core/dx12_hdr_sprite_frame.hpp` (`record_sprites_hdr`, `present_sprites_hdr`) through the existing scene frame and encode pass. New `dx12_hdr_sprite_frame_test` (WARP): opaque and half-transparent sprites within one 10-bit code of the CPU reference (sRGB decode, linear blend, `encode_pixel`) for three settings, refusals record nothing, 10-bit viewport frames and resize, 8-bit viewport refused. Not used by the app yet.
- [x] Windows CI (MSVC, CI runner, WARP, **not AMD hardware**, no HDR display):
  - on `760cdf7` (merge): full regression [51806247323](https://github.com/newuser52999/MTBStudioX-Pro/actions/runs/51806247323) (`publish=false`, publish jobs skipped) **437/437**; smoke [51806201570](https://github.com/newuser52999/MTBStudioX-Pro/actions/runs/51806201570) **332/332** (1 skipped: runtime isolation) with `MTB_TEST_NTFS_JUNCTION=1`, `clone_working_file_store_safety_test` passed; Qt editor [51806251907](https://github.com/newuser52999/MTBStudioX-Pro/actions/runs/51806251907) success (offscreen, real desktop and installed-copy self-tests: all Blueprint items ok, native compile ~2.1 s); fast build 51806249526, FidelityFX SDK binding 51806201522, Blueprint C++20 51806287812 success.
  - on `caa9e4b` (HDR sprite frame): full regression [51807897284](https://github.com/newuser52999/MTBStudioX-Pro/actions/runs/51807897284) **438/438**, including `dx12_hdr_sprite_frame_test`; smoke [51807899246](https://github.com/newuser52999/MTBStudioX-Pro/actions/runs/51807899246) **332/332** (1 skipped); fast build 51807899520 and FidelityFX SDK binding 51807899256 success.
- [ ] Still open: the app's preview through the scene frame (`CharacterPreview`/stage preview via `present_sprites_hdr` behind a user opt-in, `apply_color_space` only when the decision is HDR10); scaled render path at the governor's render size; DXR BLAS/TLAS/SBT; GPU temporal pass; any Radeon 890M or HDR-display run.

## Integration pass — 25 Dec 2026, 18:55 Perth (Claude, `claude-integration/graphics-reconcile-20261219`)

- [x] Stage 13 (`8eb0341`): `claude-physics-development` `fc51bab` merged (4 commits: SIM MAKE transit backlog, refused physics step drops queued time, sprite frame timing, hurt shake/red edge on their frame). Conflicts: `windows-smoke.yml` (kept `mtb_all_tests`, which builds the physics side's new `play_hurt_feedback_test`); `stage_play_window.hpp` (took the physics side's `play_camera::HurtFeedback`, kept this branch's Blueprint driver and project graphs).
- [x] HDR scene frame (`ccb7252`): new `Core/dx12_hdr_scene_frame.hpp`, a linear R16G16B16A16_FLOAT scene target (RTV + shader-visible SRV heap) recorded as scene PSR→RT, cleared to the SDR background in linear light, caller's scene recorder, RT→PSR, then the existing `Dx12HdrEncodePass` into a 10-bit output. Output format/size/flags and settings are checked before the first command. `Dx12Viewport` gains `back_buffer()`/`back_buffer_rtv()` for its frame recorder. New `dx12_hdr_scene_frame_test` (WARP): codes within one 10-bit code of `hdr::encode_pixel` for three settings (two frames each), refusals (8-bit, wrong size, non-RT output, bad settings, null handles, unstarted), failing scene recorder, resize, and 10-bit `Dx12Viewport` frames through it (8-bit viewport refused, stays usable). Not used by the app yet.
- [x] Linux Release, `MTB_FULL_TEST_SUITE=ON` (Ubuntu 24.04, GCC 13.3, CPU only), after stage 13: **405/405** (the DX12 tests are Windows-only).
- [x] Windows CI on `ccb7252` (MSVC, CI runner, WARP, **not AMD hardware**, no HDR display): full regression [51768248501](https://github.com/newuser52999/MTBStudioX-Pro/actions/runs/51768248501) (`publish=false`; publish-huggingface, publish-mega, test-download skipped) **432/432**, including `dx12_hdr_scene_frame_test`; smoke [51768214862](https://github.com/newuser52999/MTBStudioX-Pro/actions/runs/51768214862) **327/327** (1 skipped: runtime-isolation check) with `MTB_TEST_NTFS_JUNCTION=1`, `clone_working_file_store_safety_test` passed; fast build [51768251377](https://github.com/newuser52999/MTBStudioX-Pro/actions/runs/51768251377), Qt editor [51768254339](https://github.com/newuser52999/MTBStudioX-Pro/actions/runs/51768254339), FidelityFX SDK binding [51768214774](https://github.com/newuser52999/MTBStudioX-Pro/actions/runs/51768214774) success. The full-regression log does not print the test's own output (no `-V`), so whether the debug layer was installed on the runner is not shown; the test requires 0 errors when it is.
- [ ] Still open: the app's preview through the scene frame (sprite PSOs built for RGBA16F, a user opt-in, `apply_color_space` only when the decision is HDR10); scaled render path using the governor's render size; DXR BLAS/TLAS/SBT; GPU temporal pass; any Radeon 890M or HDR-display run.

## Integration pass — 25 Dec 2026, 15:15 Perth (Claude, `claude-integration/graphics-reconcile-20261219`)

- [x] Stage 12 (`25727a1`): `claude-physics-development` `1694f22` merged (5 commits: stage lift/door/hazard frame timing, audio stream ring thread test, sound event WAV import overwrite guard). Conflicts: `windows-smoke.yml` (kept `mtb_all_tests`); `CMakeLists.txt` (kept this branch's Win32 gate, added `sound_event_import_overwrite` to the optional-codec list); `stage_objects.hpp` (took the physics side's door/hazard timing).
- [x] Preview back-buffer format (`22a1a01`): `Dx12Viewport::start` takes R8G8B8A8_UNORM (default) or R10G10B10A2_UNORM and refuses others; `format()` survives resize. `Dx12SpritePipeline` records its RTV format and `present_sprites` refuses a mismatched one before recording. `ImagePreview` builds for `viewport.format()`, `CharacterPreview::start` takes the format. New `dx12_viewport_format_test` (WARP; fixed in `f2ddaa5`). The app still starts the 8-bit chain.
- [x] HDR10 encode pass on the GPU (`1749667`, test fix `acf2ba6`): new `Core/dx12_hdr_encode_pass.hpp`, the shader twin of `hdr::encode_pixel`, into R10G10B10A2_UNORM. `dx12_hdr_encode_pass_test` (WARP) checks every 10-bit code within one code of the CPU reference (ramps, values above the peak, NaN/inf/negative, HUD alpha NaN/inf, three settings, with/without HUD) plus refusals. A float32 emulation against the double reference (60,000 random pixels) gave at most 1 code. Not used by the app yet.
- [x] Linux Release, `MTB_FULL_TEST_SUITE=ON` (Ubuntu 24.04, GCC 13.3, CPU only), after stage 12: **401/401** (the new DX12 tests are Windows-only).
- [x] Windows CI (MSVC, CI runner, WARP, **not AMD hardware**, no HDR display): `f2ddaa5` full regression [51742021161](https://github.com/newuser52999/MTBStudioX-Pro/actions/runs/51742021161) (`publish=false`, publish jobs skipped) **427/427**, including `dx12_viewport_format_test`, `dx12_hdr_encode_pass_test`, `dx12_hdr_output_probe_test`; smoke [51742023504](https://github.com/newuser52999/MTBStudioX-Pro/actions/runs/51742023504) **323/323** (1 skipped: runtime-isolation check) with `MTB_TEST_NTFS_JUNCTION=1`, `clone_working_file_store_safety_test` passed. `1749667` (same app source): fast build [51738573008](https://github.com/newuser52999/MTBStudioX-Pro/actions/runs/51738573008), Qt editor [51738575540](https://github.com/newuser52999/MTBStudioX-Pro/actions/runs/51738575540), FidelityFX SDK binding [51738557336](https://github.com/newuser52999/MTBStudioX-Pro/actions/runs/51738557336) success. Earlier full regressions 51740158286 (viewport test fixture used the wrong texture id) and 51738570486 (`small` macro from rpcndr.h) failed and were fixed as above.
- [ ] Still open: RGBA16F scene target in the app and the encode pass into a 10-bit viewport with `apply_color_space` when the decision is HDR10; scaled render path using the governor's render size; DXR BLAS/TLAS/SBT; GPU temporal pass; any Radeon 890M or HDR-display run.

## Integration pass — 25 Dec 2026, 10:15 Perth (Claude, `claude-integration/graphics-reconcile-20261219`)

- [x] Stage 11 (`de3b786`): `claude-physics-development` `088333e` merged (5 commits). Conflicts: `windows-smoke.yml` (kept `mtb_all_tests`); `stage_effects.hpp` (took the physics side's newer contract — a crate broken near the effect limit still breaks with the debris that fits — and kept this branch's zero-damage/zero-health refusals plus reserving debris before the stage changes; `stage_effects_atomic_damage_test` rewritten to that contract). `recording_space_test` fixture fixed: its movie is now a Video asset, as this branch's `media_timeline.hpp` requires.
- [x] HDR output decision (`ee1daf6`, test fix `0ae8467`): new `Core/hdr_display_policy.hpp` (SDR/HDR10 from queried facts only; HDR10 needs the output in G2084_P2020 and PQ support from a **10-bit** chain; implausible peaks fall back to 400 nits, labelled) and `Core/dx12_hdr_output_probe.hpp` (largest-overlap output `GetDesc1`, chain `CheckColorSpaceSupport` with its real format, `apply_color_space`). `main.cpp` appends `HDR: ...` to the graphics status line; the preview chain stays 8-bit SDR. Tests `hdr_display_policy_test` (52 checks, 8/8 mutants killed) and `dx12_hdr_output_probe_test` (WARP).
- [x] CI finding: on the runner a 10-bit WARP chain reports PQ present support although the output is SDR (G22_P709, 270 nits). The policy ignores it because the output is not in HDR mode — the reason HDR10 requires both.
- [x] Linux Release, `MTB_FULL_TEST_SUITE=ON` (Ubuntu 24.04, GCC 13.3, CPU only): **396/396**.
- [x] Windows CI (MSVC, CI runner, **not AMD hardware**, no HDR display): `0ae8467` full regression [51703011125](https://github.com/newuser52999/MTBStudioX-Pro/actions/runs/51703011125) (`publish=false`, publish jobs skipped) **420/420**; smoke [51703013049](https://github.com/newuser52999/MTBStudioX-Pro/actions/runs/51703013049) **318/318** with `MTB_TEST_NTFS_JUNCTION=1`. `ee1daf6` (same app source): fast build 51700418049, Qt editor 51700420583, FidelityFX SDK binding 51700342123 success; smoke 51700342128 318/318; full regression 51700361507 failed only on the probe test (two flip chains on one window), fixed in `0ae8467`.
- [x] FSR fact check: AMD's FSR Upscaling page (gpuopen.com/amd-fsr-upscaling, "4.1.2, October 2026", FSR SDK 2.4) lists Ryzen AI 9 300/400 (incl. HX 470 / Radeon 890M, lightweight INT8 model) as supported. SDK 2.3 (June 2026) did not. The binding's rule is unchanged: report FSR 4.x only when the SDK runtime says so. CI already fetches SDK v2.4.0. No 890M run.
- [ ] Still open: 10-bit swap chain plus matching PSO formats and the PQ encode pass; scaled render path using the governor's render size; DXR BLAS/TLAS/SBT; GPU temporal pass; any Radeon 890M run.

## Integration pass — 25 Dec 2026 (Claude, `claude-integration/graphics-reconcile-20261219`)

- [x] Stage 10 (`f2b6069`): `claude-physics-development` `6b56deb` merged (survival tank axes and stick dead zone, all-or-nothing checkpoint respawn). Conflict in `windows-smoke.yml`: kept `mtb_all_tests` and the NTFS junction opt-in; the new tests are in the CMake smoke list.
- [x] Fence-safe retirement (`866ae6a`): new `Core/gpu_fence_retirement.hpp` holds a retired resource until its real fence value completes, then hands the allocation back to the existing `MtbUmaMemoryManager` (no second ledger). `Dx12Fence` gained non-blocking `signal()`/`completed_value()`. Tests `gpu_fence_retirement_test` (85 checks, 8/8 mutants killed) and `gpu_fence_retirement_dx12_test` (real fence on WARP, queue held on a gate fence). Not yet used by the app renderer.
- [x] Temporal history (`e017f94`): new `Core/lsr_temporal_history.hpp`, immutable double-buffered history with depth/normal/motion rejection and colour-box clamp. `lsr_temporal_history_test` (702 checks, 13/13 mutants killed). CPU reference, not wired.
- [x] HDR10 output (`4d7c2e6`): new `Core/hdr_output.hpp`, HUD composited in linear light before ST 2084 PQ, roll-off to display peak, full-size HUD required. `hdr_output_test` (575 checks, 7/7 mutants killed; caught and fixed a roll-off overflow). CPU reference; no swap-chain colour space or HDR display.
- [x] Linux Release, `MTB_FULL_TEST_SUITE=ON` (Ubuntu 24.04, GCC 13.3, CPU only): **390/390**. New tests also pass under ASan/UBSan, GCC `-Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror` and a Clang `-Werror` syntax check.
- [x] Windows CI (MSVC 19.52, CI runner, **not AMD hardware**):
  - `f2b6069`: full regression [51659730402](https://github.com/newuser52999/MTBStudioX-Pro/actions/runs/51659730402) **409/409**; fast build 51659733535, Qt editor 51659737181, FidelityFX 51659706425 success.
  - `e017f94`: full regression [51661657448](https://github.com/newuser52999/MTBStudioX-Pro/actions/runs/51661657448) **412/412**; smoke 51661562197 **313/313**; fast build 51661659902, Qt editor 51661662727, FidelityFX 51661562285 success.
  - `4d7c2e6`: full regression [51663627386](https://github.com/newuser52999/MTBStudioX-Pro/actions/runs/51663627386) (`publish=false`, publish jobs skipped) **413/413**, `gpu_fence_retirement_dx12_test` passed on WARP; smoke [51663629304](https://github.com/newuser52999/MTBStudioX-Pro/actions/runs/51663629304) **313/313** with `MTB_TEST_NTFS_JUNCTION=1` (`clone_working_file_store_safety_test` passed); FidelityFX SDK binding 51663629324 success (records on WARP, not executed).
- [ ] Still open: scaled render path using the governor's render size and retiring its targets through the queue; DXR BLAS/TLAS/SBT; GPU temporal pass; HDR swap-chain colour space and peak query; any Radeon 890M run.

## Integration pass — 20 Dec 2026 (Claude, `claude-integration/graphics-reconcile-20261219`)

- [x] Stage 9 (`a1589e9`): `claude-physics-development` `5e958fc` merged (MP4 edit-list reader test). Conflicts: `CMakeLists.txt` test list (kept both, alphabetical), `windows-smoke.yml` (kept `mtb_all_tests`).
- [x] Path tracing, CPU reference components (see `WindowsNext/docs/PATH_TRACING_COMPONENTS.md`): new `Core/lsr_path_bvh.hpp` (binned-SAH triangle BVH; transactional build/refit; bounded depth and stack; zero-direction slab test) and `Core/lsr_path_bsdf.hpp` (exact dielectric Fresnel with entering/exiting and TIR, GGX with height-correlated Smith and VNDF sampling, reciprocal energy-bounded metallic/roughness material, sphere-light cone sampling, power-heuristic MIS). Tests `lsr_path_bvh_test`, `lsr_path_bsdf_test`. Original code; not wired into any renderer.
- [x] Gemini path-tracing Modules 1–10 source is **not** in the repository, issue #14 or the Hugging Face dataset; no draft was imported or repaired. The new components are the baselines drafts must match.
- [x] Linux Release, `MTB_FULL_TEST_SUITE=ON` (Ubuntu 24.04, GCC 13.3, 2 cores, CPU only): **384/384**. New tests also pass under ASan/UBSan, `-Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror` (GCC) and Clang `-Werror` syntax check.
- [x] Windows CI on `011f175` (MSVC 14.52, CI runner, **not AMD hardware**): full regression [50537039174](https://github.com/newuser52999/MTBStudioX-Pro/actions/runs/50537039174) (`publish=false`) **406/406**, publish jobs skipped; smoke [50537025172](https://github.com/newuser52999/MTBStudioX-Pro/actions/runs/50537025172) **310/310**; FidelityFX SDK binding 50537024894 success (records the upscale on WARP; execution needs a real GPU).

## Integration pass — 19/20 Dec 2026, 23:05 Perth (Claude, `claude-integration/graphics-reconcile-20261219`)

- [x] Stage 7 (`c26226f`): `claude-physics-development` `0ae9e09` merged (6 commits: frame-exact gameplay timers, stage transitions, platformer abilities, stage state refusal, stalker give-up). Conflicts: `stage_objects.hpp` (took the physics side's stricter `replace_all`), `windows-smoke.yml` (kept `mtb_all_tests`).
- [x] Clone Mode (`ebdd270`): new `clone_project_analyzer_test`, 72 behavioural checks for `clone_permission_guard.hpp` and `clone_project_analyzer.hpp`. Eight failed on the old headers. **Defects fixed:** (1) root labels were compared as strings, so `/` or `\\` did not contain `/clone/staging`, and `C://Src//staging` or `C:/Other/../Src/staging` escaped the overlap check — now compared by segment (case-insensitive, either separator, `.`/empty dropped, `..` resolved, climbing above the start refused); (2) a whitespace-only licence notice counted as preserved; (3) a detected LICENSE was matched only by exact spelling although the importer treats case and separators as one path.
- [x] Graphics (`f11f0ce`): new `Core/mtb_graphics_quality_session.hpp` drives the existing `QualityGovernor` (with the RT policy) and MTB LSR Pro through `CpuRgba8Bridge` — no new governor, ledger or upscaler. Exactly one governor update per presented frame number (repeats refused and counted). Adapter facts from real queries only (`Core/dx12_adapter_facts.hpp`: DXGI desc by LUID, DXR tier, `ARCHITECTURE1.UMA`, SM 6.6, DXGI local budget); WARP is never hardware RT; FSR ray features never assumed. `main.cpp` calls `graphics_quality_tick()` after every presented preview frame and shows the plan in the performance panel; the window self-test fails if a frame gets a second update. **Not yet:** the preview still draws at window size; the plan's render size is reported, not applied (no scaled 3D render path exists to apply it to).
- [x] New tests: `mtb_graphics_quality_session_test` (49 checks, Linux + Windows, ASan/UBSan clean), `dx12_adapter_facts_test` (Windows only; WARP on CI — no hardware result claimed).
- [x] Linux Release, `MTB_FULL_TEST_SUITE=ON`: **376/376** (Ubuntu 24.04, GCC 13.3, 2 cores, CPU only).
- [x] Windows CI on `f11f0ce`: full regression [50504085517](https://github.com/newuser52999/MTBStudioX-Pro/actions/runs/50504085517) (`publish=false`) **397/397**, publish jobs skipped; smoke [50504082178](https://github.com/newuser52999/MTBStudioX-Pro/actions/runs/50504082178) **303/303**; fast build 50504087274 and Qt editor 50504089120 succeeded.
- [x] `67b32aa` (status line names the adapter and why RT is off) failed to compile on MSVC: `small` is a macro in `rpcndr.h` (full regression 50505880206). Fixed in `9d94061`: full regression [50506885634](https://github.com/newuser52999/MTBStudioX-Pro/actions/runs/50506885634) **397/397**, smoke [50506887370](https://github.com/newuser52999/MTBStudioX-Pro/actions/runs/50506887370) **303/303**; fast build 50505872222 on `67b32aa` (app unchanged since).
- [x] Window self-test on the runner (CI, **not AMD hardware**): `Adapter: Microsoft Basic Render Driver | Quality: Low | Render 389x161 of 580x240 (67%) | RT: off (Low preset) | Upscaler: LSR CPU path (FSR SDK not bound)`, 917 governor updates, 0 refused. `dx12_adapter_facts_test` on WARP: DXR 1, UMA 1, SM 6.6 1, budget measured.
- [ ] Treat vendor 0x1414 (Microsoft Basic Render Driver) as a software adapter: the runner's display adapter is not flagged `DXGI_ADAPTER_FLAG_SOFTWARE`, so the session counts it as hardware (RT stayed off only because of the Low preset).
- [ ] FidelityFX SDK 2.x binding (opt-in). Verified from AMD's ffx-api manual (gpuopen.com/manuals/fsr_sdk/getting-started/ffx-api/): load `amd_fidelityfx_loader_dx12.dll` (SDK 2.0+; `amd_fidelityfx_dx12.dll` is the pre-2.0 name) with LoadLibrary/GetProcAddress; it finds `amd_fidelityfx_upscaler_dx12.dll` (FSR 4 + legacy FSR 3/2 providers); five entry points `ffxCreateContext/ffxDestroyContext/ffxConfigure/ffxQuery/ffxDispatch`; the provider in use is read with `ffxQueryDescGetVersions` / `FFX_API_QUERY_DESC_TYPE_GET_PROVIDER_VERSION` (driver-provided versions end in ` *`). The docs do not give the full `ffxDispatchDescUpscale` field list, so the binding will be written against the SDK headers fetched in CI, not from memory. FSR 4 needs a Radeon RX 9000-series (RDNA 4) GPU per AMD's FSR 4 page; on the Radeon 890M the provider must report what the runtime query returns (expected FSR 3.1.x) or the CPU path.

## Integration pass — 19 Dec 2026 (Claude, `claude-integration/graphics-reconcile-20261219`)

- [x] Stage 6: `claude-physics-development` `a5ddb37` merged into the reconciliation branch (one conflict, `windows-smoke.yml`: kept the `mtb_all_tests` target, which builds every registered test including the physics side's new fuzz tests).
- [x] Linux: `hybrid_asset_pipeline_test` is now registered on Windows only (it includes the Win32 `AppShell/recording_publish.hpp`); the Windows inventory guard is unaffected.
- [x] Linux: `hybrid_project_files_test` exit 40 fixed. The POSIX half of the "replace blocked" case relied on a read-only file blocking `rename()`, which POSIX never does (and permission bits don't apply to root). The case now runs on Windows only, where the locked-target rollback is real.
- [x] Clone storage safety (`Core/clone_working_file_store.hpp`, `e495e2d` + `296eb68`): handle-relative directory walk (openat/mkdirat with O_NOFOLLOW; Windows directory handles held without FILE_SHARE_DELETE and checked for reparse points), exclusive randomly named partial files (O_EXCL/CREATE_NEW), no-replace publication (link+unlink or renameat2 RENAME_NOREPLACE; MoveFileExW without REPLACE_EXISTING), RAII cleanup, `write`/`write_stream` share one path. **Confirmed defect fixed:** the old store created directories outside the working folder through a symlinked parent.
- [x] New `clone_working_file_store_safety_test`: link redirection, link at destination, linked root, stale legacy partials, 8 concurrent writers to one file (exactly one wins), 8 writers into one new folder, failure cleanup incl. a throwing producer. Opt-in NTFS junction case: `MTB_TEST_NTFS_JUNCTION=1`. Passes under ASan/UBSan and ThreadSanitizer on Linux; 5 of its checks fail against the old store.
- [x] Linux Release, default suite: **290/290**. Linux Release, `MTB_FULL_TEST_SUITE=ON`: **369/369** (Ubuntu 24.04, GCC 13.3, 2 cores; CPU only, no GPU).
- [x] Windows CI found one more defect in the new store: on a failed write the partial file stayed behind, because DeleteFileW ran while its handle (opened without FILE_SHARE_DELETE) was still open. Fixed in `296eb68` (guard closes the handle first). Smoke run 50480007669 on `e495e2d` caught it; full regression 50480013285 on `e495e2d` failed only on that test (388/389).
- [x] Windows CI on `296eb68`: full regression [50481784336](https://github.com/newuser52999/MTBStudioX-Pro/actions/runs/50481784336) (`publish=false`) **389/389**, publish jobs skipped; smoke [50481013926](https://github.com/newuser52999/MTBStudioX-Pro/actions/runs/50481013926) **295/295**. On `e495e2d` (same source apart from the clone store fix): fast build 50480056528 and Qt editor 50480058366 succeeded.
- [x] NTFS junction case ran on the Windows runner (smoke workflow sets `MTB_TEST_NTFS_JUNCTION=1`): writes through a junction are refused and nothing is created outside the working folder.
- [ ] Graphics: wire LSR Pro / quality governor / RT policy into the app; opt-in FidelityFX SDK 2.x binding. AMD has not officially shipped FSR 4.1 for RDNA 3.5 (Radeon 890M); on the target machine the honest path is the SDK's analytical FSR 3.1.x, then CPU.

## Integration of all open work (2026-12-18)

Record: [WindowsNext/docs/INTEGRATION_20261218.md](WindowsNext/docs/INTEGRATION_20261218.md).

- [x] Phase 3, Clone, voice, FPS, AMD, NPU, SIM MAKE and Blueprint branches reconciled on one branch (PR 92).
- [x] `blueprint_profiler_tests` and every other registered test is built by the smoke workflow.
- [x] One project file format, version 9; the three version 8 layouts still open.
- [x] Installer and portable package built, installed and self-tested by the Qt editor workflow.
- [ ] Choose one Blueprint runtime and connect the Codex scheduler and events to it.
- [ ] Add the FPS Engine to the engine registry with a playable level.
- [ ] Add a Racing engine.
- [ ] Connect the AMD, NPU and voice pipeline modules to the app.
- [ ] Run real NPU, HIP and FSR on the Ryzen AI 470 HX.

## Claude — Windows application

All hands-on checks that need a Windows PC (speakers, file pickers, game
pads, what is on screen) are gathered, step by step and grouped by area, in
[WindowsNext/docs/HARDWARE_CHECKS.md](WindowsNext/docs/HARDWARE_CHECKS.md),
which ships in every published build's `docs/` folder.

- [x] First connect stage editor state to project saving and loading. Verify layer positions, visibility, camera and zoom after reopening a project and after recovery.
  Done on `claude-physics-development` (`ea2ca93`). `stage_editor_document_test` reopens a project, recovers an autosave and moves the project folder. Not yet tried by hand on Windows.
  Saved stage into the runtime (Claude, 2026-12-25): after a save the session
  keeps layer paths relative to the project folder, but
  `StageEditorRuntimeBridge::load` (behind `HybridProjectSession::load_stage_runtime`)
  resolved them against the process's working folder, so a saved project's
  stage never loaded unless the app ran from inside the project. It now
  resolves them under the project folder with `resolve_project_paths` (escapes
  through `..` or a symlink still refused, the old stage kept), reports the
  absolute paths it used, and accepts a layer catalogued as a Stage image, as
  the session's own check does. Files: `Source/Core/stage_editor_runtime_bridge.hpp`,
  new `Tests/stage_runtime_bridge_relative_test.cpp` (CMake foreach list and
  smoke list); it fails on the old header (check 6).
  - Tests run on Linux: the new test, `stage_editor_runtime_bridge` and
    `stage_package` with g++ C++17 `-fsanitize=address,undefined -UNDEBUG`;
    C++20 `-Wall -Wextra -Wconversion -Werror` syntax check;
    `check_test_registration.py` clean. `stage_editor_document` and
    `stage_config` include `<windows.h>` and run on the Windows CI.
  - Windows PC: save a project with stage layers, close the app, start it from
    another folder (a desktop shortcut), reopen the project and confirm the
    layers draw where they were.
- [x] Connect the basic physics provider to playable stage mode. Test landing, jumping through platforms from below and wall collision.
  Done (`ebd6071`, `c76e270`). A Play test level button opens it, and a project with stage objects plays its own stage. `stage_play_test` runs both levels end to end.
- [x] Connect the timeline audio preview below to main.cpp. Check play, pause, seek, project replacement and output device changes on Windows.
  Done (`3a908d3`, `35b1555`). Buttons add the selected asset to the timeline and remove the last clip. `timeline_audio_test` covers play, pause, seek, device changes and project replacement. The Windows hardware pass is still outstanding.
- [ ] Present decoded video frames in the viewport and verify seeking and audio alignment with a known media sample.
  AppMediaSource is connected on the integrated branch. Claude should check presentation and drift_ms() with a matched MP4 and separate WAV on Windows. See the release checks below.
  Claude, application video path on Windows: new
  `timeline_viewport_windows_video_test` (Windows only; CMake and smoke) drives
  the app's own `WindowsTimelineMediaSource` (Media Foundation) into
  `TimelineViewport` with `Tests/fixtures/timeline_colors.mp4`, exactly as
  `AppMediaSource` does minus the DX12 draw: red at 100 ms, green at 735 ms,
  drift under 100 ms, backward and forward seeks, a missing file and an
  unknown asset refused, two clips sharing one file, and close clearing the
  view. Still needs a PC: the picture on screen and real audio alignment.
  Passed on Windows in [smoke 1074345](https://github.com/newuser52999/MTBStudioX-Pro/actions/workflows/windows-smoke.yml)
  (91/91; the test decoded the real file in 0.52 s). Extended at 1146d35
  to the whole flow minus the file picker and screen: create a project in a
  folder with non-English characters, `import_mp4`, resolve through
  `timeline_mp4_path` as `AppMediaSource` does, and let the project's own
  playback clock drive the viewport through `media_video_sync` (paused
  preview, play across the change, seek back while playing, clear at the
  end). Passed in smoke at 1146d35 (1.95 s, 91/91). Left for a PC: the
  picture on screen and alignment with real audio output.
  Through the UI too (ff9f0f6): the window self-test adds the fixture with the
  real button and plays it; the viewport shows video and the playhead moves.
  Claude added a drift readout for this check: while video plays, the status panel shows "A/V drift" with the current value, range and frame count, and counts frames outside the BT.1359 limits (sound ahead by over 45 ms or behind by over 125 ms). It restarts on each seek. Record those numbers in the hardware pass. Logic in `Source/AppShell/av_drift_monitor.hpp`, covered by `av_drift_monitor_test` (CMake and smoke). Needs performance monitoring on.
  Two overlapping clips from one file (handoff after 7b803b6), by Claude after merging Codex's 7ded1bc: `WindowsTimelineMediaSource` gives both clips one reader, and the hidden clip decoded in step every tick, so the reader was pulled between two source positions and seeked twice per tick (118 seeks in one second at 60 Hz). `Source/AppShell/timeline_viewport.hpp` now parks a hidden clip when a lower clip id uses the same asset; a parked clip seeks once before it next decodes (on takeover, or when the clip driving the reader ends). Hidden clips from other files still decode in step. Codex's frame reuse is unchanged. New `timeline_viewport_shared_decoder_test` (CMake and smoke) models the shared forward-only reader: no seeks while both clips play, one seek and the right source position (5000 + elapsed) at takeover, a strict decoder that never seeks on its own, two hidden clips sharing a file behind a third, timeline seeks and clear(). It fails on the old header. It, timeline_viewport, media_timeline_video_sync, media_timeline_image_sync and av_drift_monitor passed under address and undefined behavior sanitizers and a Linux CMake Release ctest. No MinGW in this sandbox, so `windows_timeline_media_source.hpp` was not compiled here.
  - [ ] Windows: put two overlapping clips from one MP4 on the timeline (for example a split clip with the second half moved under the first). Play through the overlap and the handover; the picture should not stutter and the second clip should start on its own frame.
    Decoder side checked on Windows CI at f9f697d: `timeline_viewport_windows_video_test`
    plays two clips sharing one Media Foundation reader through the app's
    source; over the overlap the view keeps the first clip's picture with at
    most two real seeks (before the parking fix, about two per tick), and at
    the handover the second clip shows its own frame (smoke 92/92). Still
    for a PC: watching it on screen.

## Codex — modules and verification

- [x] Check audio, video and paused seeking in the Windows timeline. See the 2567293 results below for automated coverage and hardware limits.

- [x] Integrate the stage physics changes through 068c716 and run the focused physics test.
- [x] Add a timeline audio preview owner and tests in the existing mixer sink target.
- [x] Supply the video decoder adapter and tests separately from viewport work.
- [x] Check project recovery and asset validation against the integrated stage changes.
- [x] Verify the release candidate with Windows smoke, full regression and GUI launch checks. Record manual hardware results separately.

## Timeline audio interface for Claude

Include WindowsNext/Source/Core/media_timeline_audio_preview.hpp. Construct one mtb::audio::MediaTimelineAudioPreview with hybrid_engine.audio_mixer(). The mixer must outlive the preview. Use the same thread as mixer operations.

Load validated, decoded mono or stereo clips with add_asset(asset_id, std::move(decoded)). Each ID is unique per project. Call update(session.media_playback()) after each transport action and clock advance, before audio rendering. A false result means at least one clip could not start or seek. Report that failure. Call stop() before device changes and reset() before replacing the project or its audio buffers. Destroy the preview before the mixer. This helper handles audio only.

## Timeline video interface for Claude

The Windows adapter is in `WindowsNext/Source/Core/windows_timeline_video_sink.hpp`. The native regression fixture is a silent 64×64 MP4 generated with FFmpeg. It has a red upper half and blue lower half for the first 500 ms, then solid green through 1000 ms. It can be used to check channel order, vertical orientation and seek behavior.

- Initialize COM on a decoder worker and call MFStartup before constructing readers. Shut down MF after all readers have been released. Decoding is synchronous, so keep it off the UI and audio threads.
- Construct `mtb::media::WindowsTimelineVideoSink` with a resolver that returns an absolute, validated local asset path and a nonthrowing callback accepting a clip ID and a temporary RGBA image pointer. Copy the pixels before returning. A null pointer removes the clip. Do not retain the pointer.
- Own a MediaTimelineVideoSync on that worker. Pass immutable playback snapshots with a valid timeline through update. Close all readers on project or device replacement. Have the UI consume the latest frame for each active clip.
- Check pause, backward seek, repeated playback, missing media, project replacement and real audio/video alignment. These viewport checks remain open even if the decoder test passes.

Claude's integrated source through 35b1555 includes editor persistence, a stage play window and timeline audio controls. Pending checks above include interactive Windows validation.

### Single viewport option

For the Windows UI a simpler alternative to managing a worker and a sink is `mtb::media::WindowsVideoPreview` in `windows_video_preview.hpp`. Construct one on demand. It owns a thread and initializes COM and Media Foundation there. On each tick submit the selected active video clip with `request(validated_absolute_path, clip.id, clip.source_in_ms + clock.position_ms() - clip.start_ms, clock.seek_revision())`. Poll `take(result)` on the UI thread. A true return supplies a result. Check `result.ok` before uploading `result.frame`, which owns its RGBA pixels. On a failed result, clear the old frame and tell the user. Call `reset()` on project changes and when leaving preview. Destroy the worker outside window teardown callbacks that need immediate return. Use one approach per viewport to avoid decoding twice.

## Viewport handoff after Claude's 7b803b6

Codex implemented the four video methods requested by the stage handoff. Claude owns the final application connection in main.cpp. For the existing synchronous viewport, include `windows_timeline_media_source.hpp` and derive AppMediaSource from `mtb::app::WindowsTimelineMediaSource`. Keep the existing WIC load_image override. Implement `std::filesystem::path video_path(std::uint64_t id) const override` to resolve a validated, imported local asset under the active project root. Return an empty path on failure. Update the no-decoder message, retain viewport cleanup before COM shutdown and verify two overlapping clips that share one file.

This base class owns Media Foundation startup and shutdown. The synchronous interface can stall during file opening or long seeks. For asynchronous rendering, the separate WindowsVideoPreview worker above can drive a selected clip. Avoid running both paths for the same video.

For video import, call `mtb::media::probe_timeline_video(file, info)` on a COM-initialized thread with an absolute local path and `mtb::media::VideoMetadata info{}`. On success use info.width, info.height and info.duration_ms. The probe decodes the first frame, so keep it off the UI thread for large files.

## Stage editing and audio verification

The integrated Windows build at bf1b294 passed 149 regression and 52 smoke tests, including video metadata and end-of-stream handling. The audio mixer now applies master bus volume to clips and streams alike. The editor changes through Claude's 8bf2479 add object editing. The expanded hybrid_asset_pipeline_test checks those editor operations through Save As, fallback from a damaged autosave and asset recovery. Verify the actual stage controls on Windows before release.

The integrated build at 9822207 passed 150 Windows regression tests and 53 smoke tests, including pre-play validation after recovery. Claude's next update through 0017fda passed the four focused portable sanitizer tests for engine services, transport economy, fighting input and team elimination before Windows verification.

A local two-thread simulated mixer run at 48 kHz with 480-frame callbacks and the default 16,384-frame queue delivered all 34,560,000 stereo frames over 12 minutes with no underruns. A separate 20-minute run with a 4,096-frame queue and smaller producer writes delivered 57,600,000 frames in order but inserted silence during 12,181 empty frame reads. These runs exercised the buffer and mixer without a hardware audio device.

## Media audit after 4fc1cef

The streaming WAV reader now rejects truncated files and duplicate data chunks. Non-finite float samples stop the stream before clamping. The timeline mixer rejects offsets that would wrap back to the beginning. Added regression cases in wav_stream_decoder_test and media_timeline_mixer_sink_test. The smaller stream buffer remains sensitive to producer delays. Check hardware playback with the default queue before changing latency settings.

## Settings and panel integration through 4a6787e

The atomic_file helper reserves a separate staging directory per save. It preserves existing .tmp files for manual recovery and skips occupied staging slots. The new policy supersedes the prior stale-file cleanup expectation. Tests cover overlapping writes and cleanup after errors. Both atomic_file_test and panel_layout_test passed locally with address and undefined behavior sanitizers. The panel arrangement model still needs visible UI verification.

## AudioSR companion

See [AudioSR setup and import](integrations/AudioSR/README.md). The optional launcher produces a separate WAV for Import WAV sound. FFmpeg adapter tests with simulated inference passed, and the C++ decoder accepted a matching PCM16 fixture. Windows setup and real model inference still need verification.

## Character builder and audio comparison

Integrated Claude through edaf8aa. The character model, panel sections and theme tests passed locally under sanitizers. AudioSR now has original and enhanced playback controls in its separate Windows launcher. Simulated controls and adapter tests passed. Windows audio hardware and real inference remain unverified.

## Project recovery

See [Windows recovery steps](WindowsNext/docs/PROJECT_RECOVERY.md). Owner authorized the project recovery dialog only in main.cpp. The save and recovery helpers verify snapshots, protect rotating history, preserve damaged originals and offer missing-file recovery. hybrid_project_files_test covers repeated timers, exclusive writers, failed rotation, interrupted saves and corrupt fallback. Verify the dialog and status line interactively before release.

## Local video generation

[Windows video companion](integrations/VideoGeneration/README.md) provides optional Wan generation and separate camera pose export. Synthetic MP4 and pose tests passed. GPU rendering and editor timeline wiring remain open.

## MP4 import and playback

The owner approved only video controls in main.cpp. The Timeline panel accepts local MP4 pictures up to 128 MiB, including preview.mp4 from the Wan companion. Save the project first. Import MP4 appends the decoded duration and adds an Animation record. Save again to persist. The reader is synchronous and larger files may pause the UI. The original MP4 command imports picture only. Use **Import MP4 with audio** for sound. The project folder holds a separate copy with an integrity hash. hybrid_asset_pipeline_test exercises the Windows round trip, invalid input cleanup and tamper detection. Hardware presentation and A/V alignment require manual verification.

## Windows release checks for a6e8cd1 (2026-12-13)

All three GitHub Actions jobs tested the same source revision on `codex/windows-integrated`, including Claude through `edaf8aa`.

- [Full regression](https://github.com/newuser52999/MTBStudioX-Pro/actions/runs/49102616852) passed 155/155.
- [Smoke](https://github.com/newuser52999/MTBStudioX-Pro/actions/runs/49102616540) passed 58/58.
- [GUI launch](https://github.com/newuser52999/MTBStudioX-Pro/actions/runs/49102620444) passed. The process was alive and had a main window after three seconds. This check does not exercise controls or establish a clean shutdown.

### Long recordings

Saved project WAV clips stream through TimelineAudio. Use the dedicated timeline buttons for long audio or the separate [LongAudio](tools/LongAudio/README.md) helper. The general asset picker retains its size limit.

The native 48 kHz test played 50 minutes and the Windows harness under Wine played the last 40 minutes of the imported copy without inserted silence. These runs began before the high-rate adjustment. The revised queues passed 60 format cases and 220 additional stereo trials at 192 kHz.

- [x] Free-space check robustness (Claude, 2026-12-24). `Source/AppShell/recording_space.hpp`: the "Free at least N MiB more" shortfall now saturates instead of wrapping when a damaged header reports a size near 2^64 (it used to ask for 64 MiB), and the available-space label switches to GB where MB would have read "1024 MB". New `recording_space_test` (CMake and smoke) covers exact fits and one-byte misses, unknown space, saturation, labels, the 8 MiB recheck interval of `RecordingSpace`, the specific error it throws, and `recording_placement` / `recording_fits` (a later sound moves the append point but never becomes the video target; 24-hour bounds). It fails on the old header. It and `media_import_job_test` passed under address and undefined behavior sanitizers and a Linux CMake Release ctest. Nothing new to see on a PC beyond the existing low-space import line.

### Pending manual Windows checks and Claude handoff

- [ ] Listen to a long WAV near the beginning and end. Pause, seek, switch output devices and reopen the project. Record the Windows version, output device, sample rate and any gaps.
  - [x] Stream ring across threads (Claude, 2026-12-25). Long WAVs reach the
    audio callback through `Source/Core/audio_stream_buffer.hpp`, a lock-free
    one-producer, one-consumer ring that `audio_stream_buffer_test` had only
    checked on one thread. New `Tests/audio_stream_buffer_threads_test.cpp`
    (CMake foreach with Threads, and smoke) checks the ring against a model
    over 20,000 random pushes and reads at stereo and mono sizes 2 to 16
    (partial pushes when full, underflow count, End only after the last frame,
    no pushes after finish, reset), refuses 0 or 3 channels, a huge size and
    null input, and runs a real decoder thread against a reader thread (every
    frame once, in order, both channels from the same frame). It also repeats
    the case where the reader waits on an empty ring while the writer pushes
    its last frame and finishes at once, 2,000 times. The header needed no
    change. The test fails on two broken copies: a relaxed write-index publish
    (ThreadSanitizer reports the race) and End returned as soon as "finished"
    is seen (the last frame is lost, every run). It passed under address and
    undefined behavior sanitizers, ThreadSanitizer (20 repeat runs), C++20
    `-Werror`, and a Linux CMake Release ctest; `check_test_registration.py`
    clean. Still needs a PC: the listening check above, since gaps from a
    slow disk or device switch are not modeled.
- [ ] Align a visible flash in an MP4 with a click in a separate WAV. Check the start, a late seek and resume. Record measured drift and any visible mismatch. Check embedded audio using the LongAudio helper as well.
- [x] Claude connected long audio import, WAV alignment and MP4 sound extraction to the editor in 5ac7cb3. The worker creates a project copy and asks before switching.
  See "Editor import and timeline editing" below.


## Audio and video sync • 2567293

The viewport retains a paused frame, updates on paused seeks and clears
on Stop. TimelineAudio checks the mixer cursor as the shared clock advances.
A voice more than 60 ms behind is repositioned on the next update after it
has rendered. The mixer cursor measures source consumption. It cannot
measure speaker latency. Likewise, viewport drift measures the age of the
decoded frame relative to the playhead, not the physical display delay.

[LongAudio](tools/LongAudio/README.md) now extracts the last imported
MP4's first audio track or aligns a full external WAV. The helper creates
a project copy, preserves the source trim and avoids playing past the video
end. It also retains the existing append mode. The MP4 reader handles a
leading empty edit followed by one normal media edit. Other edit layouts
rely on the decoder timestamps.

### Checks on the integration branch

- [Windows full regression](https://github.com/newuser52999/MTBStudioX-Pro/actions/runs/49107862897) passed 155/155. [Smoke](https://github.com/newuser52999/MTBStudioX-Pro/actions/runs/49107863027) passed 58/58. [GUI launch](https://github.com/newuser52999/MTBStudioX-Pro/actions/runs/49107866358) passed.
- The native video test compared decoded color changes to WAV impulses
  across pause, seek and a simulated render stall. The asset pipeline
  test checked extraction, delayed AAC, external WAV alignment, project
  reopening and silent MP4 rejection.
- Two local timed runs used real WAV playback in the mixer with synthetic
  video timestamps. The 35-minute run at 48 kHz and 25 fps started before
  the later importer and trim changes. The 10-minute run resampled
  44.1 kHz to 48 kHz with 60 fps timing. Both passed sample checks
  through 88 simulated stalls, 43 pause/resume cycles and 29 seeks total.
- The standalone Windows helper ran under Wine in all three command-line
  modes. Five projects reopened through HybridEngine, with 236 audio
  impulse positions checked. The GUI picker and physical sound/display
  output still need a Windows device pass.

### Editor integration

Integrated through Claude's 7cf3c28. See the release checks below.
The built-in audio commands now use a COM-initialized worker. Still
check a paused backward seek, resume and output device change on hardware.

### MP4 edit-list reader test (Claude, 2026-12-19)
- [x] `Source/Core/mp4_audio_timing.hpp` (the reader that keeps a delayed MP4
  soundtrack in place when Media Foundation starts it at zero) parses
  untrusted files but was reached only by the Windows-only asset pipeline
  test. New portable `Tests/mp4_audio_timing_test.cpp` (CMake foreach list
  and windows-smoke list): the three fixtures (timeline_delay.mp4 gives
  253 ms and 31 AAC packets; the other two give 0), built files for every
  mix of version 0/1 mvhd, elst and mdhd, track order, 64-bit and to-end box
  sizes, rounding to 100 ns, the one-day limit, the 15 layouts left to the
  decoder, the 6 that give a delay without a packet count, broken sizes,
  empty/short/missing files and folders, 20,000 tiny boxes before moov, and
  20,000 random mutations (answer always 0..1 day, repeatable, a packet
  count only with a delay). No change to the header was needed: no defect
  found. Three hand-made faults in a copy of the header (rounding, edit
  count, version check) each fail the test.
  - Tests run on Linux: g++ C++17 `-fsanitize=address,undefined -UNDEBUG`;
    C++20 `-Wpedantic -Wconversion -Werror` syntax check; Linux CMake Release
    build and CTest of the new target; `check_test_registration.py` clean
    (271 files, 178 smoke targets).
  - Windows PC: nothing new by hand; the alignment checks above still apply.
    Windows CI runs the new test.

## Restored timeline recordings • 527b2ea

If a WAV was unavailable when preview started, restore it to its original
path and seek or pause and resume. TimelineAudio now retries failed WAV
registrations at those transport changes. This avoids repeated disk probes
during normal playback. The project can remain open.

The regression in WindowsNext/Tests/timeline_audio_test.cpp reproduced
the stale failure before the change to WindowsNext/Source/AppShell/timeline_audio.hpp.
Five local sanitizer tests passed. Two overlapping clips recovered in
600 local cycles and 600 Windows executable cycles under Wine. Four
real-time runs verified 120 click levels before and after recovery.

[Windows launch](https://github.com/newuser52999/MTBStudioX-Pro/actions/runs/49109920520)
passed. Follow [smoke](https://github.com/newuser52999/MTBStudioX-Pro/actions/runs/49109916510)
and [full regression](https://github.com/newuser52999/MTBStudioX-Pro/actions/runs/49109916983)
for the native test results.

## Editor import and timeline editing • Claude

The long audio importer now runs inside the editor. Beside the timeline are
**Import MP4 with audio**, **Sync external WAV to video** and **Append long
recording**, each calling `import_long_wav` on its own thread
(`Source/AppShell/media_import_job.hpp`). Before anything is saved or copied the
window checks for a saved project, a video on the timeline for the two video
modes, a playable mono or stereo WAV under 24 hours and enough free space, and
names the problem it finds. Progress shows beside a **Cancel import** button;
cancelling removes the staging files as any failure does. When the copy is
ready the window offers to open it, through the ordinary Open path with its
recovery checks.

The built-in picker validates WAVs a chunk at a time with `inspect_recording`
and copies them without holding them in memory, so project WAVs are no longer
limited to 128 MiB. Adding a WAV to the timeline reads its length from the
header. Sound events and voice lines keep their in-memory limit.

The timeline has a scrub bar, a clip list, and **Split here**, **Move here**,
**Trim start**, **Trim end** and **Remove clip** at the playhead
(`Source/AppShell/timeline_edit.hpp`).

### Shared edit for Codex to review

`Source/AppShell/long_wav_import.hpp` gained an optional `ImportControl*` on
`import_long_wav` and optional progress spans on `inspect_recording` and
`recording_hash`. With no control passed, behaviour is unchanged, including the
original `copy_file` path. With one, the recording is copied in 1 MiB chunks so
it can report and stop. Please check this against your streaming tests.

### Also fixed

- Eight controls shared command ids: the animation range fields used 160-175
  with Save project, Load project, Recover autosave and both audio dropdowns;
  Stage finisher shared 153 with the P2 sprite columns field, so it never turned
  on; the controller test text shared 141 with the engine dropdown.
  `WindowsNext/tools/check_window_layout.py` now reports overlaps, clipped
  controls and shared ids.
- Platforms given a speed in the stage editor become lifts with a path.
- Play mode uses the platformer ability system: K or the left shoulder raises a
  shield that stops hazard damage, L or the right shoulder heals, and mana
  refills over time.
- A fall or death in play mode fades the stage to black through
  `StageTransitionSystem`, puts the player back while it is dark and fades in.

### Tests

`media_import_job_test`, `timeline_edit_test`, and new cases in
`stage_object_editor_test` and `stage_play_test`, all registered in CMake and
the smoke workflow. Portable tests pass on Linux; Windows runs are linked from
the pull request.

### Still to check by hand on Windows

- [ ] Import an MP4 with sound through **Import MP4 with audio**, cancel once
  part way, then let it finish and open the copy.
- [ ] Append a WAV over 128 MiB with the built-in picker and play it from the
  timeline.
- [ ] Split, trim and move a clip while listening; drag the scrub bar.

## Windows integration • c497b89 • December 13, 2026

[Application download](https://github.com/newuser52999/MTBStudioX-Pro/actions/runs/49112481711/artifacts/16676270336)
and [recovery instructions](WindowsNext/docs/PROJECT_RECOVERY.md).

- [Full Windows suite](https://github.com/newuser52999/MTBStudioX-Pro/actions/runs/49112481711) passed 157/157, including the project file, timeline edit, media job and hybrid asset tests.
- [Windows smoke](https://github.com/newuser52999/MTBStudioX-Pro/actions/runs/49112482325) passed 60/60 and [GUI startup](https://github.com/newuser52999/MTBStudioX-Pro/actions/runs/49112484458) passed. The layout script checked 180 controls.
- The recovery dialog and autosave command can find numbered interrupted
  checkpoints. A local Windows executable under Wine ran 900 simulated
  interrupted-save cycles. An independent sanitizer test checked 500
  timestamp orderings with all 48 recovery paths.
- Timeline WAV range checks now cover the furthest required source
  position across clips. Tested rejection of a legacy WAV one millisecond
  too short, recovery from a valid alternate and refusal to overwrite
  different WAV bytes at the Save As destination.
- The importer reports decoded frame counts and polls cancellation during
  MP4 hashing and audio decoding. Eighteen cancellation cases under Wine
  left no extra files. A combined test imported embedded audio and an
  external WAV, trimmed, moved and split clips, then restored four edits
  per project after an interrupted save. All 100 audio pulses matched.
  Wine reported a video negotiation warning. Native Windows separately
  passed the decoded video fixture tests.

### Next handoff

- ~~ChatGPT: make the project keep its dialogue.~~ Taken over by Claude at the
  owner's request (2026-12-14), so ChatGPT does not need to do it. Please
  merge `claude-physics-development` before touching
  `hybrid_project_session.hpp` or `hybrid_project_persistence.hpp`:
  - Project files are now `MTBHYBRID 8`. After the stage state block comes a
    dialogue count and one line per cue: `id start_ms end_ms voice_asset_id
    "text" "locale"` (std::quoted). Version 7 files open with no lines; a
    damaged block refuses the whole load and keeps the open project.
    `HybridProjectSession::dialogue()` returns the `DialogueTrack`; `create()`
    clears it. Test: `dialogue_persistence_test`.
  - The Text and dialogue panel (new band 3220-3460, `PanelId::TextEditor`,
    renamed "Text and dialogue") lists lines and adds, changes and removes
    them; logic in `Source/AppShell/dialogue_edit.hpp`, test
    `dialogue_edit_test`. Lines under the playhead show in the timeline's
    subtitle area (control 256). The window self-test drives the panel
    through its buttons, checks the lines survive save and reopen, and checks
    the line appears at 600 ms over the test MP4.
  - Still open: the playhead only moves within timeline clips
    (`MediaTimelinePlayback::duration_ms`), so a line placed after the last
    clip cannot be previewed yet. Lines are drawn in the subtitle text area,
    not on the DX12 picture. `voice_asset_id` is not set from the UI.
  - [x] Playhead past the last clip (Claude, 2026-12-18): the timeline clock
    now runs to the end of the last dialogue line as well as the last clip.
    `MediaTimelinePlayback` gains a tail (`set_tail_ms`, `tail_ms`) and
    `clips_end_ms()`; `duration_ms()` is the later of the two. A shorter tail
    pulls a playhead left past the end back and stops it; an unchanged tail is
    not a seek; `bind()` drops it; Play works with dialogue lines and no clips.
    `HybridProjectSession` sets the tail from its dialogue on every
    `media_playback()` and `update_media_*` call, so line edits, project open,
    recovery and new projects follow without extra calls in `main.cpp` or the
    Qt editor. New clips still go at the end of the last clip
    (`timeline_mp4.hpp` and the native Add button now use `clips_end_ms()`).
    Play's message now names dialogue lines too.
    - Files: `Source/Core/media_timeline_playback.hpp`,
      `Source/Core/hybrid_project_session.hpp`, `Source/AppShell/timeline_mp4.hpp`,
      `Source/AppShell/main.cpp`; new `Tests/dialogue_playhead_extent_test.cpp`
      (CMake foreach list and `windows-smoke.yml`).
    - Tests run on Linux: the new test (clock part; the session part is
      Windows-only through `image_wic.hpp`) with g++ C++17 ASan/UBSan
      `-UNDEBUG` and C++20; both parts with a stub `image_wic.hpp` under
      ASan/UBSan, with `dialogue_persistence`, `hybrid_project_session`,
      `hybrid_project_persistence`, `media_timeline_playback`, the four
      `media_timeline_*_sync`, `media_timeline_mixer_sink`,
      `media_playback_router`, `timeline_audio` and `timeline_viewport*`.
      MinGW g++ 13 C++20 build of the new test and `-fsyntax-only` of
      `main.cpp`. Wine does not start in this sandbox, so the Windows run is
      the smoke CI.
      Passed on Windows CI at af3a2d1: smoke 145 tests including
      `dialogue_playhead_extent_test` (session part too); fast builds with the
      window self-test, Qt editor and Blueprint C++20 green.
  - [x] Kept voices sound on the timeline (Claude, 2026-12-18). The note above
    that `voice_asset_id` is not set from the UI is out of date: Speak selected
    line already keeps the take in the saved project and links it to the line.
    What was missing here is playing it back. Brought over from
    `claude-voice/kept-dialogue-playback-20261218` (79f4a19, built on the PR 92
    line, not on this branch), adapted to this branch's panel layout:
    `TimelineAudio::update_dialogue` drives Codex's `DialoguePlaybackController`
    with the project WAV source while the timeline plays (`KeptDialogueVoices`
    caches each take by ID and content hash, remembers failures until a pause
    or stop), pause/stop/reset silence the lines, an unsaved project plays
    none. New **Play kept voice** button (control 317; 315 is Stage view) on row 3422 next to a
    narrower voice list and Speak button; it plays the selected line's kept
    take on the mixer's Voice bus and says when no sound device is running.
    With the playhead tail above, a project with only dialogue lines now plays
    them aloud. Window self-test gains `PlayKeptVoice` after the first save
    (speak, keep, play kept, save again; skipped when Windows has no voices).
    The Kokoro workspace from that commit is not brought over.
    - Files: `Source/AppShell/timeline_audio.hpp`, `Source/AppShell/main.cpp`,
      `Source/AppShell/window_self_test.hpp`, `Source/Core/dialogue_playback_controller.hpp`
      (`<cmath>`), `CMakeLists.txt` (`timeline_audio_test` links the optional
      codec decoder), `Tests/timeline_audio_test.cpp` (`kept_dialogue_voices`:
      plays only inside the line, missing file reported once, pause/seek
      back/stop/reset, unsaved project, other engine), `Tests/window_self_test_test.cpp`,
      `docs/VOICE_PLAYBACK_20261218.md`.
    - Tests run on Linux: `timeline_audio`, `voice_line_player`,
      `project_wav_dialogue_audio_source`, `window_self_test` and
      `dialogue_edit` with g++ C++17 ASan/UBSan `-UNDEBUG`; `timeline_audio`
      also C++20 `-Wall -Wextra` (no new warnings). No MinGW here, so
      `main.cpp` is checked by the Windows CI build.
    - First Windows CI at ed12fb5: the window self-test failed its new
      `PlayKeptVoice` step. The button had taken id 315, which Stage view
      already uses, so the click opened the stage view instead. Moved to 317.
      New `main_control_ids_test` (CMake foreach list with the path to
      `main.cpp`, and smoke list) reads `main.cpp` and fails when two controls
      of the main window share a command id; it fails on ed12fb5 ("control id
      315 is used on lines 1232 1270") and passes now (134 ids). Run with g++
      C++17 ASan/UBSan `-UNDEBUG`, C++20 `-Werror`, and Linux CMake/ctest with
      `timeline_audio_test` and `window_self_test_test`.
      Passed on Windows CI at c4d217a: the window self-test logged "Playing
      kept voice 1 for line 1 (2.4 s); no sound device is running" and passed
      `PlayKeptVoice`; smoke (with `main_control_ids_test` and
      `timeline_audio_test`), Qt editor and Blueprint C++20 green.
    - [ ] Windows PC: save a project, speak a line, press Play on the timeline
      across it (it sounds once, stops at its end, again after seeking back),
      pause mid-line (silent), and press Play kept voice with and without
      speakers.
    - [ ] Windows PC: add a dialogue line a few seconds after the last clip,
      drag the scrub bar to it and press Play; the line shows in the subtitle
      area and the playhead stops at the line's end. Remove the line while
      parked past the clips; the playhead moves back to the last clip's end.
  - [x] Captions on the picture (Claude, 2026-12-18). The note above that lines
    are drawn in the subtitle text area, not on the DX12 picture, is now out of
    date: subtitle clips and dialogue lines under the playhead are also drawn on
    the timeline picture, white text on a translucent dark band near the
    bottom, centred and wrapped to the picture's width (text a sixteenth of the
    picture height, 10 to 96 px; at most two fifths of the height, keeping the
    last lines). New `Source/AppShell/subtitle_overlay.hpp`: portable placement
    and compositing plus a `SubtitleOverlay` cache (GDI runs only when the text
    or picture size changes; the composite only when the frame or text
    changes; a failing or throwing rasterizer shows the plain frame), and
    `gdi_text_mask` (Segoe UI, grey-scale antialiasing) on Windows. `main.cpp`
    builds the caption text once (`timeline_captions()`, shared with the text
    box) and uploads the overlay's picture; the preview re-uploads when the
    overlay's revision changes. The window self-test's `CheckTimelineVideo`
    step now also checks that the line at 600 ms is drawn on the picture.
    - Files: `Source/AppShell/subtitle_overlay.hpp`, `Source/AppShell/main.cpp`,
      new `Tests/subtitle_overlay_test.cpp` (CMake foreach list and
      `windows-smoke.yml`; its Windows part runs the real GDI rasterizer),
      `docs/HARDWARE_CHECKS.md` section 5.
    - Tests run on Linux: `subtitle_overlay_test` with g++ C++17 ASan/UBSan
      `-UNDEBUG`, C++20 `-Wall -Wextra -Wconversion -Werror`, and Linux
      CMake/ctest; `main_control_ids`, `dialogue_edit` and `av_drift_monitor`
      with ASan/UBSan. MinGW g++ 13 C++20 build of the test (with the GDI
      part) and `-fsyntax-only` of `main.cpp`. No Wine here, so the GDI part
      and the self-test step run on the Windows CI.
      Passed on Windows CI at 9e18b58: smoke 148 tests including
      `subtitle_overlay_test` (real GDI rasterizer); the fast build's window
      self-test logged "Dialogue line drawn on the timeline picture"; Qt
      editor and Blueprint C++20 green.
    - [ ] Windows PC: play an MP4 with a dialogue line over it; the line reads
      clearly on the picture at 720p and 1080p, with accents and Japanese, and
      the video does not stutter while it shows.
  Verified on Windows at 9e4ba60: smoke 95/95 (dialogue_edit,
  dialogue_persistence) and the fast build's window self-test passed every
  step, including "add, change and remove dialogue lines" and "reopen the
  saved project (stage and dialogue intact)". The first smoke run (e4a195d)
  caught a damaged-file case accepting `en"` as a language; fixed in 9e4ba60.
  Full regression [49230855663](https://github.com/newuser52999/MTBStudioX-Pro/actions/runs/49230855663)
  at 4d5c3e1: 191/191, window self-test all steps passed; published as
  `v2026.12.14.114-4d5c3e1` (includes the stage zoom fix).
  - [ ] Hardware: see `HARDWARE_CHECKS.md` section 5, Text and dialogue panel.

- Claude: the UI currently says nothing changed after cancellation or
  failure. The editor saves the project before the audio worker runs.
  For MP4 imports the added picture may already be in that save.
  Clarify that cancellation applies to the audio copy only.
  Done: see "Recording import and recovery" below (`import_outcome.hpp`,
  `import_outcome_test`). Only the hardware check remains.
- Hardware: verify the file pickers, visual playback, speaker output and
  cancellation messaging on a Windows PC. The GUI launch check only
  establishes that a main window appeared.
- Gameplay work after 7cf3c28, including 0151a41, is outside this tested
  integration revision. Run a separate verification pass before release.
  Claude verification pass (Linux, sanitizers): stage_play, survival_play,
  platformer_abilities, platformer_controller, survival_runtime,
  survival_inventory, survival_controls, stage_character_health and
  character_model tests pass. Two Survival Horror fixes in
  `Source/Core/survival_play.hpp`: a NaN or infinite stick reading now counts
  as centred (before, update failed and the window restarted the level), and a
  hurt player at the locked door can use a medkit (before, "Locked" blocked
  healing there). New `survival_play_edge_test` (CMake and smoke) covers both,
  plus frame-time limits, holding use, the door keeping the stalker out,
  progress kept after being caught, a finished level and reset; it fails on
  the old header.
  Platformer play mode, two more fixes in `Source/Core/stage_play.hpp` and
  `Source/AppShell/stage_play_window.hpp`: after a failed update the play
  window now calls `StagePlay::recover()`, which restarts the project's own
  stage (before, it dropped to the built-in test level); and jump, attack,
  shield or heal pressed while the respawn fade goes dark are dropped (before,
  a held jump made the player leap the moment they reappeared). New
  `stage_play_recovery_test` (CMake and smoke) covers both and fails on the old
  header; `stage_play_test` still passes. No MinGW here, so the window header
  is checked by the Windows build only.
  - [ ] Hardware: play the Survival Horror level with keyboard and an Xbox pad
    (tank and modern), get caught once, heal at the cellar door, escape.
  - [ ] Hardware: in the platformer test level, shield (K / LB) against a
    hazard, heal (L / RB), and fall off to see the respawn fade.
  Platformer heal at full health (Claude, after 063ab38): in
  `Source/Core/stage_play.hpp`, a heal pressed at full health is now dropped
  without casting (before, it spent 20 mana and started the 6 s heal cooldown
  while restoring nothing, so a player who tapped heal early could not heal
  when actually hurt). The press is not kept for later; the shield is
  unchanged. New `stage_play_heal_test` (CMake and smoke) covers the test
  level and a project stage, a held and repeated press, the shield still
  casting, and a heal working once hurt; it fails on the old header (check 2:
  mana 80, cooldown 6). It, stage_play, stage_play_recovery and
  physics_character_cancel passed under address and undefined behavior
  sanitizers, plus a Linux CMake Release ctest.
  - [ ] Hardware: in the platformer, press heal (L / RB) at full health and
    confirm the mana bar does not drop; then get hurt and heal.
  Platformer keys and coins (Claude, after 280791b): in
  `Source/Core/stage_play.hpp`, a pickup that a locked door asks for is now a
  key and every other pickup a coin. Before, a key also counted as a coin
  ("Coins" went up by one for the key), and only the test level's key id 30
  set "Key yes", so a project stage's own door key never showed on the HUD
  while a coin that happened to have id 30 did. The choice is made before the
  door unlocks (unlocking clears the door's key). New
  `stage_play_pickup_test` (CMake and smoke) covers a coin with id 30, a
  project key, a pickup named by an unlocked door, one key for two doors and
  restart; it fails on the old header (check 3). `stage_play_test` check 29
  now expects the editor stage's key as a key, not a coin. It, stage_play,
  stage_play_recovery and stage_play_heal passed under address and undefined
  behavior sanitizers, plus a Linux CMake Release ctest.
  - [ ] Hardware: in a project stage with a locked door, pick up its key and
    confirm the HUD shows "Key yes" without adding a coin.
  Play window input: both play windows now map keyboard and Xbox pad through
  `Source/Core/play_input_map.hpp` (no `<windows.h>`), so the mapping is tested
  on any platform. Changes: the d-pad now moves the player in Survival Horror
  (before, it did nothing there; up/down walk, left/right turn or strafe); a NaN,
  infinite or out-of-range stick counts as centred or is clamped, so the
  keyboard keeps working; pressing d-pad left and right together no longer
  forces right. New `play_input_map_test` (CMake and smoke) covers dead zones,
  bad sticks, d-pad, a disconnected pad, restart on the press edge, and both
  levels moving from mapped input. It, stage_play, stage_play_recovery,
  survival_play and survival_play_edge passed under address and undefined
  behavior sanitizers. Both window headers and main.cpp passed a MinGW
  syntax check; layout check 180 controls, 0 problems.
  - [ ] Hardware: in Survival Horror, walk and turn with the Xbox d-pad in tank
    and modern controls; hold Start and confirm the level restarts only once.
  Breakable crates near the effect limit (Claude, 2026-12-25): in
  `Source/Core/stage_effects.hpp`, a crate broken while the effect list was
  nearly full gave no debris and `damage_and_emit` reported failure although
  the crate was already gone. It now breaks into as many pieces as still fit
  (up to the usual twelve) and reports the hit. Effects faster than 1e6 units
  a second are refused, and a step never leaves an effect at a non-finite
  place. New `stage_effects_capacity_test` (CMake and smoke); it,
  stage_effects, stage_play and stage_play_recovery passed under address and
  undefined behavior sanitizers, plus a Linux CMake Release ctest.
  - [ ] Hardware: in the platformer, break a crate (J / X) and watch the
    debris; nothing else should change.
    Tank diagonals (Claude, 2026-12-24): in classic tank controls, W+D or a
    d-pad diagonal walked at 71 % speed and turned at 71 % rate, because both
    axes went through one round dead zone and were scaled to the unit circle.
    `Source/Core/survival_controls.hpp` now gives tank mode a dead zone per
    axis (throttle and steering on their own, rescaled from the zone's edge,
    over-range clamped); modern controls keep the round zone. A little
    sideways drift while walking forward no longer steers. New
    `Tests/survival_tank_axes_test.cpp` (CMake foreach list and smoke list):
    full speed and turn on diagonals, per-axis zone and rescale, one second
    of W+D is a half turn on a 3.5/pi circle, modern diagonal unchanged, and
    20,000 random readings (steering only from x, speed only from y). Fails
    on the old header (check 3).
    - Tests run on Linux: the new test, `survival_controls` and every other
      test that includes the survival, `play_input_map` or `stage_play`
      headers (Windows-only `hybrid_project_session_test` aside) with g++
      C++17 `-fsanitize=address,undefined -UNDEBUG`; C++20 `-Wpedantic
      -Wconversion -Werror` syntax check; Linux CMake Release build and CTest
      of the new target; `check_test_registration.py` clean (272 files, 179
      smoke targets).
    - Windows PC: in tank controls hold W+D (and the d-pad diagonal); the
      character should walk at full speed while turning at full rate.
    Stick dead zone (Claude, 2026-12-24, next run): `play_input::survival`
    zeroed each stick axis under 0.2 on its own before `ControlPolicy`, so
    in modern controls pushing nearly straight up could not lean left or
    right (a cross-shaped dead zone) and a small diagonal push did nothing.
    `Source/Core/play_input_map.hpp` now judges the stick as one round zone
    (0.2); once off centre, an axis whose key is up takes the stick value as
    it is (`ControlPolicy` shapes it per style), and a held key gives way
    only to a clear push on its own axis. Drift inside the circle still
    leaves the keys alone; the d-pad still wins. New
    `Tests/survival_stick_radial_test.cpp` (CMake foreach list and smoke
    list): lean and small diagonal reach the game, drift is centred, keys
    against the stick, bad and over-range axes, disconnected pad, and the
    test level in modern controls moving sideways from the lean. Fails on
    the old header (check 1).
    - Tests run on Linux: the new test, `play_input_map` and
      `survival_tank_axes` with g++ C++17 `-fsanitize=address,undefined
      -UNDEBUG`; the new test with C++20 `-Wall -Wextra -Werror`
      (`-Wno-misleading-indentation` for the existing one-line stage headers).
    - Windows PC: in modern controls push the stick nearly straight up and
      lean it slightly; the character should drift that way, not snap to
      straight ahead. A resting stick should not creep.
  Survival MTBX1 provider, direct coverage by Claude: `BridgeMotion`
  (`Source/Core/survival_bridge_motion.hpp`) was reached only through
  `SurvivalPlay`. New `Tests/survival_bridge_direct_test.cpp` (CMake foreach
  list and smoke list) drives it alone: matches the built-in scene motion on
  open floor, stops flush at a wall and slides along it, no catch on the
  seams of touching tiles, a door opening between steps, a host teleport not
  undone, a size change re-attaching the body, refused steps (bad frame
  time, size or pose) leaving the pose untouched, zero-sized solids skipped,
  install as MTBX1, and 12,000 random steps in a walled room in both control
  styles never inside a wall. No defect found; the header is unchanged.
  Noted, not changed: a body the host places inside a wall passes through it
  on the bridge, while the scene fallback only lets it walk out; play mode
  never places the player inside a wall today.
    - Tests run on Linux: the new test and `survival_bridge_motion` with g++
      C++17 `-fsanitize=address,undefined -UNDEBUG`; the new test with C++20
      `-Wall -Wextra -Werror`.
    - Windows PC: nothing new beyond the Survival Horror hardware pass above.
  Play window picture fit (Claude, 2026-12-24): both play windows scaled their
  fixed view with a floating-point factor that truncated, so for about one
  window size in 25 the picture came out a pixel short on the side that
  should touch the window edge (a 388x218 window showed 387x217, leaving a
  black strip along the bottom). The sizing now lives in
  `Source/AppShell/play_view_fit.hpp` (no `<windows.h>`): integer maths, the
  limiting side always equals the window side, the picture is centred, and the
  picture plus four bars cover the window exactly once. A minimised window, a
  zero or negative size or a view too thin to show paints one black bar and
  skips StretchBlt; very large sizes use 64-bit products.
  `Source/AppShell/play_window_view.hpp` uses it. New `play_view_fit_test`
  (CMake foreach list and `windows-smoke.yml`) checks exact fit and pixel
  tiling for every window up to 90x90 with five view shapes, a sweep of common
  sizes, broken and huge sizes, and 4,000 random cases; check 3 fails on the
  old formula. Ran under g++ C++17 ASan/UBSan `-UNDEBUG`, a C++20
  `-Wpedantic -Wconversion -Werror` syntax check and a Linux CMake Release
  ctest; both play window headers and `main.cpp` passed a MinGW g++ C++20
  `-fsyntax-only` check. `check_test_registration.py` clean.
  - [ ] Hardware: resize each play window to odd sizes and maximise it; the
    picture should touch both edges on its limiting side with no thin black
    line, and minimising and restoring should not flicker or error.
  Character builder wardrobe (fd68d60, after 7cf3c28), load pass by Claude:
  `Source/Core/character_model.hpp` now saves measures with all 17 digits and
  restores the caller's stream precision (before, reopening rounded e.g. a
  height of 1.7234567891 to 1.72346, so each save and reopen drifted). Opening a
  file now refuses what the builder never writes: a full-body outfit together
  with an upper or lower piece, a piece name with a tab or line break, rig steps
  on without Create rig, cloth or hair physics without the cloth and hair rig
  step, a character code wider than `wchar_t` (would have been cut to 16 bits on
  Windows) and unpaired UTF-16 surrogates; Windows surrogate pairs still load.
  New `character_model_load_edge_test` (CMake and smoke) fails on the old
  header; it and `character_model_test` passed under address and undefined
  behavior sanitizers and a Linux CMake Release ctest.
  - [ ] Hardware: in the character builder, set a height with many decimals,
    dress a full-body outfit, save, open by name and confirm nothing moved.
  Physics character frames (Claude, after 8900e99): in
  `Source/Core/platformer_physics_character.hpp`, `prepare` now steps a copy
  of the motion and keeps it only after the provider accepts the velocity
  (before, a refused or NaN velocity still used up the jump press, coyote time
  and grounded state, and could leave NaN in the motion). Both platformer and
  survival `PhysicsCharacter` gained `prepared()` and `cancel()`: when the world
  step or resolve fails, cancel puts the body back at the last resolved
  position and frees the next `prepare` (before, the character refused every
  later prepare until the level was rebuilt). `Source/Core/stage_play.hpp`
  cancels the frame on a failed step before returning false. New
  `physics_character_cancel_test` (CMake and smoke) covers a refused jump kept
  for the next frame, NaN tuning, cancel after a failed step and a failed
  resolve, a provider refusing the position, cancel after detach, and the
  survival character; it does not compile against the old headers. It,
  platformer_physics_character, survival_physics_character, stage_play,
  stage_play_recovery and platformer_controller passed under address and
  undefined behavior sanitizers, plus a Linux CMake Release ctest.
  - [x] Windows CI: smoke run includes `physics_character_cancel_test` (GitHub
    jobs have not started since 8920427 because of an account billing block).
    Passed in [smoke 49196041927](https://github.com/newuser52999/MTBStudioX-Pro/actions/runs/49196041927)
    at 7f00f07 (87/87) and the full suite at f6cbccc.
  Stage editor and play camera from PR #11 (phone Claude's 553c464 and
  e1c7d67), edge pass by Claude: Undo/Redo now move the history only when the
  project accepts the restored stage (`EditHistory::undo/redo(current, apply)`
  in `Source/AppShell/stage_object_editor.hpp`); before, a refused restore
  left the history one step ahead of the screen, so the next Undo skipped a
  step and Redo "restored" what was already shown. Snap on something already
  on the grid (`on_grid`) and Make start active on the active start point no
  longer add empty undo steps (main.cpp). `play_camera.hpp` ignores a NaN or
  infinite player size, view or tuning value instead of turning the camera
  NaN for the rest of the level. New `stage_edit_history_edge_test` (CMake
  and smoke) fails on the old headers; it, stage_object_editor and
  play_camera passed under address and undefined behavior sanitizers and
  through a Linux CMake Release build. main.cpp passed a MinGW C++17 syntax
  check; layout check 190 controls, 0 problems.
  - [ ] Hardware: in the stage editor, nudge, snap, duplicate and set a start
    point, then Undo and Redo each (buttons and Ctrl+Z / Ctrl+Y); snap twice
    and confirm the second snap adds no undo step.
  - [x] Stage editor promise fuzzed (Claude, 2026-12-19): "either editor
    leaves a playable stage playable". New `Tests/stage_editor_edit_fuzz_test.cpp`
    (CMake foreach list and `windows-smoke.yml`) runs 250 random editor
    actions on each of 300 stages that pass `check_stage` (drag and resize,
    lift end, door key, Apply, Add, nudge, snap, duplicate, free place + Add,
    dropping and adding start points, undo and redo): after every accepted
    action the stage still passes `check_stage` and Play loads it; a refused
    one changes nothing; ids unique and numbers finite; undo/redo give back
    the exact recorded states. It found two holes in `checked_edit`
    (`Source/AppShell/stage_object_editor.hpp`), both now refused:
    Apply could turn a door's key pickup into something else, or key a door
    to an object that is not a pickup (Play then said "has a door whose key
    is not a pickup"; new `PlaceRefusal::KeyInUse`, "a locked door needs it
    as its key", and `NotAPickup` for the door itself); and a hazard already
    over a start point could be Applied into a wall or breakable there,
    because "already covering" did not tell hurting from blocking (now two
    separate problem bits). The test fails on the old header at either hole.
    - Tests run on Linux: the new test with g++ C++17
      `-fsanitize=address,undefined -UNDEBUG` (5 s) and a C++20 `-Werror`
      syntax check; stage_object_editor, stage_object_checked_edit,
      stage_edit_history_edge, stage_object_place, stage_lift_key_drag,
      stage_view_drag, stage_play_editor_soak, stage_start_point_blocked,
      stage_start_point_place and stage_play_start under ASan/UBSan;
      `check_test_registration.py` clean. No MinGW here.
    - Still open (owner's call): removing an object is not checked in either
      editor, so deleting a door's key pickup or the ground under a start
      point still leaves a stage Play refuses (it names the problem).
    - Windows PC: in the native editor, select a pickup that is a door's key,
      change its kind and press Apply; it should stay a pickup with "Not
      changed: a locked door needs it as its key."
  Play window exit, by Claude: neither play window could be closed without the
  mouse. Both now close on Esc, or when the pad's Back (View) button is held
  for half a second; a quick tap does nothing. This wires the previously
  unused `Source/Core/button_gestures.hpp` through a new
  `play_input::ExitGesture` in `Source/Core/play_input_map.hpp`; the
  windows `stage_play_window.hpp` and `survival_play_window.hpp` call it each
  tick and show "Esc: close" in the help line. An Esc still held when a
  window reopens must be released first. New `play_exit_gesture_test` (CMake
  and smoke) passed under address and undefined behavior sanitizers with
  play_input_map, button_gestures, stage_play and survival_play; main.cpp
  passed a MinGW C++17 syntax check; layout 190 controls, 0 problems.
  - [ ] Hardware: in each play window press Esc, then reopen and hold Back on
    an Xbox pad; confirm a short tap of Back keeps playing.
  Fighting preview facing, by Claude: fighters chose east or west by hand
  (`x < other.x ? 0 : facings/2`), so two fighters on the same spot both
  turned west. main.cpp now uses `sprite_facing::face_toward`, a new helper in
  the previously unused `Source/Core/sprite_facing.hpp` (wired for the first
  time): east/west for any facing count, including two-way atlases, and the
  current facing is kept when level or when a position is not a number.
  New `sprite_face_toward_test` (CMake and smoke) and `sprite_facing_test`
  passed under sanitizers; main.cpp MinGW C++17 syntax check passed.
  - [ ] Hardware: in the fighting preview walk one fighter through the other
    with a pad and confirm each turns once as they cross.
  Survival Horror on the MTBX physics bridge, by Claude: the player now moves
  through the shared `PhysicsBridge` with its basic provider (survival motion
  provider MTBX1), the same path platformer play uses, by wiring the
  previously unused `Source/Core/survival_physics_character.hpp` through the
  new `Source/Core/survival_bridge_motion.hpp`. `survival_play.hpp` installs it
  by default. If the bridge refuses a step, that step finishes on the built-in
  scene motion and the level carries on (before, any failed step restarted the
  level); reset returns to the bridge. On the real level both providers
  walked identical paths over 2,000 scripted frames (zero divergence). New
  `survival_bridge_motion_test` (CMake and smoke); it, survival_play,
  survival_play_edge, play_input_map, survival_motion_providers,
  stage_physics_basic and stage_play passed under sanitizers; main.cpp MinGW
  C++17 syntax check passed.
  - [ ] Hardware: play the Survival Horror level to the exit; movement and
    wall sliding should feel unchanged.
  Fighting preview knockback on the MTBX physics bridge, by Claude: a fighter
  who takes a hit now slides away from the attacker (320 units/s, friction
  stops it within about 45 units), stopping at the arena edges and never
  passing the other fighter. New `Source/Core/fighting_knockback.hpp` drives
  the previously unused `fighting_physics_runtime.hpp` (new `place()` so the
  bridge starts from where walking left each fighter). main.cpp detects a hit
  as the opponent's HP dropping during `MatchRuntime::tick`; walking stays
  with `move_fighters`. New `fighting_knockback_test` (CMake and smoke); it,
  fighting_physics_runtime, fighting_movement and fighting_movement_contact
  passed under sanitizers; main.cpp MinGW C++17 syntax check passed; layout
  190 controls, 0 problems.
  - [ ] Hardware: in the fighting preview land hits near the middle and near
    a wall; the hit fighter should slide back briefly and never pass through.
  - [x] Stage editor zoom (open, Claude): Zoom in/out scales about the view's
    top-left corner, so the stage slides away while zooming. The projection
    in `Source/Core/parallax_rig.hpp` is `zoom*(offset - camera*depth)`, so
    moving the camera can only re-centre depth-1 layers; depth-0 backdrops
    still scale from the corner. A proper fix changes how saved stages are
    drawn and needs the owner's agreement first. `parallax_camera.hpp` is
    unused and its `zoom_at` assumes a different projection.
    Fixed by Claude with the owner's approval (2026-12-14): `Rig::project`
    in `parallax_rig.hpp` takes an optional pivot, the screen point that stays
    fixed while zooming: `pivot + zoom*(offset - camera*depth - pivot)`. The
    default pivot {0,0} is the old formula, so other callers and saved
    files are unchanged. `stage_background.hpp`,
    `stage_editor_runtime_bridge.hpp` and `hybrid_project_session.hpp` pass
    it through, and `dx12_character_preview.hpp`'s `stage_frame` uses the
    view centre. What changes for saved stages: at zoom 1 they draw exactly
    as before; a stage saved at another zoom now opens scaled about the
    centre instead of the top-left corner. Nothing in the file format
    changed. New `stage_zoom_anchor_test` (CMake foreach and smoke) checks
    the centre stays put at every zoom and depth, zoom 1 and the default
    pivot are unchanged, a backdrop grows outward evenly, and a non-finite
    pivot is refused; `stage_editor_runtime_bridge_test` now also checks the
    pivot passes through. Both, with parallax_rig and stage_background,
    passed under address and undefined behavior sanitizers. Windows: smoke
    [49224007748](https://github.com/newuser52999/MTBStudioX-Pro/actions/runs/49224007748)
    93/93 and fast build passed at ca9ed14.
    - [ ] Hardware: zoom in and out on a stage; the middle of the view stays
      in the middle (in `HARDWARE_CHECKS.md` section 5).
  Fighting preview walking (Claude, after dbbf9a2): `move_fighters` in
  `Source/Core/fighting_movement.hpp` moved both fighters as one step and
  refused the whole step when they would overlap. So when P1 held toward P2,
  P2 was frozen too and could not walk away, and P1 stopped one step short of
  contact. A NaN stick on either pad (even a disconnected one) froze both
  fighters. Now each fighter moves on its own: a fighter walking into the other
  stops exactly at contact, the other keeps its move, two fighters walking
  together share the gap, an overlapping start only allows moves apart, and a
  fighter in the air may walk over but never past the other. A NaN, infinite
  or disconnected stick counts as centred; invalid stage size, speed or step
  still return false and leave positions alone. `fighting_movement_test` check
  2 now expects contact (x=40) instead of a refused step. New
  `fighting_movement_contact_test` (CMake foreach and smoke, with
  `fighting_movement_test` added to smoke) fails on the old header at check 1.
  Both, plus fighting_stage_runtime, fighting_scene, fighting_dynamic_hitboxes,
  fighting_match_runtime and gameplay_runtime_audio, passed under address and
  undefined behavior sanitizers, and a Linux CMake Release ctest. main.cpp is
  unchanged (it ignores the return value).
  - [ ] Hardware: open the fighting preview with two pads, hold P1 into P2 and
    walk P2 away; P2 should move and P1 should stay touching without overlap.
  Fighting preview soak (Claude, after 49ec712): new
  `fighting_preview_soak_test` (CMake foreach and smoke) runs main.cpp's
  fighting preview step (move_fighters, FightingStageRuntime::step,
  build_fighter_hitboxes, MatchRuntime::tick for both teams) for 24 seeded
  matches across Solo, Trio and Six, automatic and manual replacement, with
  and without the lava finisher, on random pads including NaN, infinite,
  out-of-range and disconnected sticks. It found one bug: `move_fighters` in
  `Source/Core/fighting_movement.hpp` checked the contact gap as a difference
  (`right-left<width`) while `Bounds::intersects` adds (`left+width>right`),
  so stopping at contact could leave the fighters overlapping by one rounding
  step (seed 14: x 8.95283 and 48.95283, difference 39.999999999999996), which
  the hurtboxes and finisher overlap then saw. The gap is now tested with the
  same sum. `fighting_movement_contact_test` check 16 reproduces it (fails on
  the old header at check 16 / exit 27; the soak fails at exit 4). Both, plus
  fighting_movement, fighting_stage_runtime, fighting_scene,
  fighting_dynamic_hitboxes, fighting_match_runtime and gameplay_runtime_audio,
  passed under address and undefined behavior sanitizers, and a Linux CMake
  Release ctest. main.cpp is unchanged. Nothing new needs a Windows PC beyond
  the pad check above.
  Start points inside doors and breakables (Claude, after b0c99de): the
  stage check before Play (`check_stage` in
  `Source/AppShell/stage_object_editor.hpp`) only looked for start points inside
  static ground. Collision only pushes the player out of something they moved
  into, so a start point overlapping a locked door let the player walk straight
  past it without the key, and one inside a breakable crate walked through the
  crate (reproduced in `StagePlay`: x 296 to 686 through both). The check now
  reports a start point inside ground, a door that is not open or an unbroken,
  colliding breakable; one-way platforms, pickups and hazards still pass. The
  message reads "has a start point inside ground, a closed door or a
  breakable". New `stage_start_point_blocked_test` (CMake foreach and smoke)
  fails on the old header at checks 1, 2, 3, 11 and 15; it,
  stage_object_editor, stage_edit_history_edge, stage_play and
  stage_play_recovery passed under address and undefined behavior sanitizers,
  plus a Linux CMake Release ctest. main.cpp is unchanged.
  - [ ] Hardware: in the stage editor, drag a start point onto a locked door,
    press Play and confirm the message; move it beside the door and confirm
    the door still blocks until the key is picked up.

### Combined Windows verification — aed1633

Codex integrated Claude through 749bcac and the recording checks in 69c36e1.
The editor and standalone importer share recording_placement.hpp. Changes to
media_import_job.hpp and long_wav_import.hpp reject an append past 24 hours
or an external WAV ending at or before the last video's source trim before
copying. Tests in media_import_job_test.cpp and hybrid_asset_pipeline_test.cpp
cover exact boundaries and verify that the worker leaves no staged files.

- [Full Windows run](https://github.com/newuser52999/MTBStudioX-Pro/actions/runs/49115402589) passed 157/157. All 157 WindowsNext test filenames matched executed tests.
- [Smoke](https://github.com/newuser52999/MTBStudioX-Pro/actions/runs/49115403631) passed 60/60. [Fast build and GUI launch](https://github.com/newuser52999/MTBStudioX-Pro/actions/runs/49115405420) passed. Layout scan found no issues in 180 controls.
- [Windows x64 ZIP](https://github.com/newuser52999/MTBStudioX-Pro/actions/runs/49115402589/artifacts/16676654149) matched GitHub SHA-256 c5495088586fabca65bcedd3933eb562f266b87a5f391787c99f7fc18dea28c7.
  Extract both files together. Keep resize_rgba.cso beside MTBStudioX Pro.exe.
  If MSVCP140 or VCRUNTIME140 is missing, install the
  [Microsoft x64 Visual C++ runtime](https://aka.ms/vs/17/release/vc_redist.x64.exe).
  Windows N editions need the Media Feature Pack for Media Foundation.
  MAP and PDB files belong in the diagnostics build only.
- Local checks on the import fix under Wine passed 18 cancellation cases and
  recovered 50/50 audio pulses each for extracted and externally aligned audio.
  Interactive hardware playback and file dialogs still need a Windows PC.
- Claude handoff for main.cpp, poll_long_audio: 749bcac handles preflight.
  After save_open_project succeeds, cancellation or failure of MP4 audio
  extraction leaves the saved video intact. Replace the two generic
  "Nothing was changed" status messages for this mode. Test cancel after
  progress starts, then reopen the original project and check for one video.
  Done by Claude after merging c4b61a4. `poll_long_audio` now takes its
  wording from `Source/AppShell/import_outcome.hpp`. For Import MP4 with audio,
  cancel and failure say the video stays saved in the project without sound and
  that no copy was made. Failure also points to Sync external WAV to video and
  Remove clip. The WAV modes say the saved project is unchanged and no copy was
  made. `import_outcome_test` covers both modes and is registered in CMake and
  smoke. It passed locally under address and undefined behavior sanitizers, and
  main.cpp passed a MinGW syntax check.
  - [ ] Hardware: cancel an MP4 sound import after progress starts, reopen the
    original project and confirm it holds one video and the status line matches.
- [x] Codex replaced the fixed MP4 free-space estimate and connected
  interrupted recording recovery. See the verification notes below.

## Recording import and recovery — Windows integration

Codex changes c4b61a4, b7fbdf9 and a103dbc are included in 7e29de6.
The editor and standalone tool now share the chunked WAV copy routine.
See [recording recovery](WindowsNext/docs/PROJECT_RECOVERY.md#if-recording-import-stops-unexpectedly)
for the user steps and [LongAudio](tools/LongAudio/README.md) for the helper.

- Core sound extraction uses the decoded rate and channels, the clip's
  source endpoint, the RIFF size limit and optional decoder padding.
  The 128 MiB limit on input MP4 assets is separate and unchanged.
- AppShell checks available space before output, during long writes and
  before saving. The dedicated import error reaches the status dialog.
  A preflight estimate can exceed actual output if audio ends early.
- The publication guard prevents a second importer or a recovery attempt
  from taking the staged WAV during publication. The editor's recovery
  fallback verifies the generated name, WAV range and fingerprint.
  Incomplete imports without a verified snapshot require a fresh attempt.
- Regressions in media_import_job_test and hybrid_asset_pipeline_test
  exercise low space, rename failures, collisions, Unicode paths, corrupt
  staged audio, live writer exclusion and rollback after a failed load.
- Additional local checks under Wine included 18 cancellations and nine
  forced stops covering all three file moves in each import mode. All nine
  recovered both clips. In a generated one-hour 48 kHz stereo test,
  the source hashes stayed unchanged. Recovery, save and reopen preserved
  60 timed tones and 120 silent positions over 180 out-of-order mixer seeks.
  Simulated disk pressure stopped extraction at four checkpoints without
  leaving new files. These checks cover process interruption, not device
  failure or physical power loss.
- The Wine video decoder could not open the test fixture. Use native
  Windows CI for the full video pipeline. Hardware speakers, file pickers
  and cancellation on an interactive Windows desktop still need a manual check.

### Verified Windows package — 7e29de6

- [Full suite](https://github.com/newuser52999/MTBStudioX-Pro/actions/runs/49121111240) passed all 162 tests. Every WindowsNext test source was represented.
- [Smoke suite](https://github.com/newuser52999/MTBStudioX-Pro/actions/runs/49121110520) passed 65/65. [Fast build and GUI launch](https://github.com/newuser52999/MTBStudioX-Pro/actions/runs/49120841601) passed on the same commit.
- [Download the x64 build](https://github.com/newuser52999/MTBStudioX-Pro/actions/runs/49121111240/artifacts/16679801194).
  The downloaded ZIP matched SHA-256 `238f201e5cb945a90e04f1649ba480c0cb62acda1923460de918723bee60d638`.
  Extract both files together. The release contains the x64 GUI executable
  and its compiled compute shader. The diagnostic symbols stay in the fast build.
- The new recovery conversion warning was resolved. The build still reports
  the existing test assertion flag override and deprecated codecvt conversion.
  Claude removed the codecvt warning. `main.cpp` no longer uses
  `std::codecvt_utf8_utf16` (deprecated in C++17, removed in C++26). Stage
  load/save/export, the stage backup fallback and the fighter roster now read
  and write through `Source/Core/utf8_text_file.hpp`. Reading drops a UTF-8 BOM,
  so a `.mtbStage` saved in Notepad loads. Invalid bytes become U+FFFD instead
  of failing the whole file. Writing emits no BOM, so saved files keep the same bytes as before.
  New `utf8_text_file_test` (CMake and smoke) covers 1–4 byte text, surrogate
  pairs, BOM, truncated/overlong/surrogate/out-of-range bytes, and stage and
  roster round-trips with Unicode paths. It and stage_package passed under
  address and undefined behavior sanitizers (stage_config_test needs
  windows.h, so Windows CI only). main.cpp passed a
  MinGW C++17 syntax check; layout check 180 controls, 0 problems.
  - [ ] Windows: confirm the MSVC build log no longer shows the codecvt
    warning, then save, reopen and export a stage whose image path has
    non-ASCII characters, and assign a roster sprite from such a folder.
  Claude checked the fast build and smoke logs for b2b9f06: no codecvt
  warning remains. The only warning left was D9025 ("overriding '/DNDEBUG'
  with '/UNDEBUG'"), printed 146 times. CMake now calls `mtb_keep_asserts()`
  for every test: on MSVC it force-includes `Tests/keep_asserts.hpp` (which
  undefines NDEBUG) instead of passing /UNDEBUG; other compilers keep
  -UNDEBUG. New `assert_enabled_test` (CMake and smoke) fails if NDEBUG is
  still defined or assert() does not evaluate its condition, so a Release
  build can never compile the regression checks out silently. Ran it under
  address and undefined behavior sanitizers with -DNDEBUG plus -UNDEBUG, with
  the forced include, and with NDEBUG alone (fails as intended); a Linux CMake
  Release configure built and passed it and utf8_text_file_test.
  - [x] Windows CI: confirm the next build log has no D9025 lines and the
    smoke and full suites still pass. Done on 0a6e399: no D9025, codecvt or
    MSVC warning lines in the fast build, smoke or full logs.

### Codex local video verification

The integration branch includes the PR #11 stage controls through f968746.
The RGB32 reader accepts a pixel-width stride only for an exactly packed
buffer and keeps the original row orientation. A short seek lead-in
preserves the original frame time on the 100 ms fixture. Checks at 499 ms
and 735 ms cover both sides of the color transition.

All 69 Windows smoke targets passed with exit codes read from child
processes under Wine, including media_timeline_video_sync_test and
hybrid_asset_pipeline_test. The x64 application cross-linked with
LLVM-MinGW and local Windows library flags. Native Windows CI and the
full suite still need verification after GitHub Actions billing is restored.

### Codex timeline integration on Claude's f8c912d

- In `Source/AppShell/timeline_audio.hpp`, failed whole-file decodes retry on seek, resume or output restart. Repeated ticks still avoid loading the same missing file. Covered by `timeline_audio_test`.
- In `Source/Core/media_timeline_video_sync.hpp`, overlapping video clips present in priority order so the next clip can display immediately when the first decoder fails. Covered by `timeline_viewport_test`.
- `hybrid_audio_integration_test` now prints diagnostics only on failure and keeps the fake backend alive until the engine is destroyed.
- Local x64 Release cross-build with LLVM-MinGW and Wine 10. The app window opened, responded and closed with exit 0. All 70 smoke tests passed. Of 166 registered full tests, 161 passed and five DX12 sprite tests reported the configured skip code 77 (WARP unavailable). Windows SDK shader compilation and `dx12_resize_test` require the native MSVC build. The cross-build used local SDK header case, link flags, assertion and fixture path settings. The three portable timeline audio, viewport and video sync checks also passed under ASan and UBSan.
- Claude handoff for the stage camera in `play_camera.hpp`. Check a jump from x=20 to 900 on a 960-wide stage with a 640-wide view. Stage clamping hides a jump longer than the cut distance. Also check a lift raising the world top coordinate from -400 to -370, where easing can briefly leave the camera outside the bounds. Keep the new finite-input guards. Native audio device changes, WARP and hardware presentation still need Windows checks.
  Done by Claude after merging b1ad2df. Both cases reproduced, then fixed in
  `Source/AppShell/play_camera.hpp`: a cut is now also triggered when the
  player's centre moves more than `cut_distance` in one update (before, the
  20→900 jump became a 320 px pan with the player off screen until the camera
  caught up), and the lead snaps with that cut. The eased position is held
  inside the current stage bounds every frame, so the -400→-370 lift no longer
  shows above the new top (before, y=-398 on the next frame). New
  `play_camera_bounds_test` (CMake and smoke) covers both, a vertical respawn,
  the right edge pulling in, a stage shrinking below the view, ordinary
  running still easing, NaN guards and reset; it fails on the old header.
  It, play_camera, parallax_camera, stage_camera_transition, survival_camera,
  stage_play and stage_play_recovery passed under address and undefined
  behavior sanitizers, plus a Linux CMake Release build with ctest.
  - [ ] Hardware: in the platformer, fall off and respawn far from the death
    point on a stage just wider than the window; the view should cut, not pan.
    Ride a lift at the top of a tall stage and watch for a strip above it.

### Codex audio reimport verification after Claude's 8920427

- `Source/Core/media_timeline.hpp` keeps a shared source record until the last audio clip using it is removed. `Source/AppShell/timeline_audio.hpp` uses that record to invalidate old decoded samples when a new import reuses an ID. The project file format is unchanged.
- `Tests/timeline_audio_test.cpp` reproduces stale samples after a same-ID import and covers a changed path, a changed hash, a legacy file with neither change, and two clips sharing one recording. The timeline audio, editing, playback and audio sync tests passed under ASan and UBSan.
- [x] Claude handoff for `HybridEngine::remove_project_asset` in `Source/Core/hybrid_engine.hpp`. A temporary Windows test created an imported background with ID 1, added an image clip for asset 1 and called `remove_project_asset(1)`. It returned true and deleted the file and catalog entry while leaving the clip. Please reject removal when any timeline clip still uses the asset, before stopping audio or touching the file. Check single and bulk deletion, including successful removal after deleting the last referencing clip.
  - Claude (this run): `remove_project_asset` now calls the existing `asset_has_dependents` check (sound-event bindings and timeline clips) before stopping audio or touching the file. New `project_asset_in_use(id)` lets the asset browser in `main.cpp` skip referenced assets before `timeline_audio.stop()`, in both single and bulk delete. The confirmation and status text now mention timeline clips.
  - Test: `Tests/project_asset_removal_test.cpp` (registered in the CMake foreach list and `windows-smoke.yml`). It covers single refusal, bulk delete removing only the unused asset, the engine refusing without the pre-check, an asset used by two clips staying protected until the last clip goes, then removal succeeding.
  - Run here: cross-compiled cleanly with MinGW-w64 g++ 13 (`-UNDEBUG`); `main.cpp` passes a MinGW `-fsyntax-only` check. The engine header needs `windows.h`, so it cannot run under Linux ASan/UBSan, and Wine crashes on start in this sandbox, so the test has not been executed yet.
  - [ ] Windows PC or Codex Wine: run `project_asset_removal_test`, `hybrid_engine_test` and `hybrid_asset_pipeline_test`. (Tests done on native Windows CI: all three passed in [full run 49197263485](https://github.com/newuser52999/MTBStudioX-Pro/actions/runs/49197263485) at f6cbccc, 183/183. The in-app deletion check below still needs a PC.) In the app, try deleting an asset that has a timeline clip (single and multi-select): it should be skipped with timeline audio still playing.
- The LLVM-MinGW x64 build opened and closed cleanly under Wine. All 71 smoke tests passed, including Claude's camera bounds test. The full run passed 162 of 167 tests with five configured WARP skips. MSVC-only shader compilation, DX12 resize and real audio devices remain unverified. GitHub's native build and smoke jobs for 8920427 failed without recorded steps.

### Codex timeline video verification after Claude's 8f2f070

- [x] Ran `project_asset_removal_test`, `hybrid_engine_test` and `hybrid_asset_pipeline_test` on Wine. All three passed, including single and bulk removal checks. The interactive Windows check with live audio remains open.
- `Source/Core/windows_video_reader.hpp` exposes the next sample boundary through `Source/AppShell/windows_timeline_media_source.hpp`. `Source/AppShell/timeline_viewport.hpp` now reuses the displayed frame inside that interval, updates its drift, and avoids invalidating the visible video when a hidden still changes. Explicit seeks still refresh the picture.
- `media_timeline_video_sync_test` previously failed at check 125. The MP4 fixture now keeps one viewport revision at 735, 768 and 799 ms and advances at 800 ms. `timeline_viewport_test` covers decoder calls, hidden stills, seeking and sources without boundary information. Both tests, image sync and drift monitoring passed portable ASan and UBSan checks.
- The x64 LLVM-MinGW build opened, responded and closed with exit 0 under Wine. All 72 smoke tests passed. Of 168 full tests, 163 passed and five DirectX sprite tests skipped with code 77. The MSVC-only resize shader was outside this build. GitHub's native jobs for 8f2f070 failed with no recorded steps.

## CI runner

- [x] GitHub refused hosted Windows jobs while the repository was private
  (Actions billing). The owner made the repository public on 2026-12-13, so
  the three Windows workflows run on GitHub's `windows-latest` machines again
  (`runs-on: ${{ vars.WINDOWS_RUNNER || 'windows-latest' }}`). Do not use a
  self-hosted runner while the repository is public. If it goes private again,
  see [WindowsNext/docs/SELF_HOSTED_RUNNER.md](WindowsNext/docs/SELF_HOSTED_RUNNER.md).
  Done when fast build, smoke and full suite pass on hosted runners.
  Verified on 0a6e399 (2026-12-13), the first native Windows CI since
  b2b9f06: [fast build](https://github.com/newuser52999/MTBStudioX-Pro/actions/runs/49180652881)
  passed; [smoke](https://github.com/newuser52999/MTBStudioX-Pro/actions/runs/49180652899)
  passed 79/79; [full suite](https://github.com/newuser52999/MTBStudioX-Pro/actions/runs/49181085305)
  passed 175/175, one per WindowsNext test file. This covers all Claude and
  Codex work through 7ded1bc. x64 artifact `MTBStudioX-Pro-WindowsNext-x64`,
  sha256 `d0a113ee8d80a0a650eaf60e3cfea8ea569e75daaa40b1d13ed2e8f6a405005e`.
  Hardware checks above (speakers, file pickers, pads, video drift) still
  need a Windows PC.
  Claude batch through 6719580 (play window exit, fighter facing, module
  status): [smoke](https://github.com/newuser52999/MTBStudioX-Pro/actions/runs/49186254306)
  82/82 and [full suite](https://github.com/newuser52999/MTBStudioX-Pro/actions/runs/49186788098)
  178/178 (one per test file) passed with no MSVC warnings.

## Hugging Face distribution

- [x] Verified builds go to the dataset
  [mtbstudio1/studio](https://huggingface.co/datasets/mtbstudio1/studio).
  `.github/workflows/windows-build.yml` (full regression, run by hand) now has
  a `publish-huggingface` job. It runs only after every Windows test passed,
  only in this repository and only for `claude-physics-development` or
  `codex/windows-integrated`, using the `HF_TOKEN` secret (never printed).
  It uploads the x64 ZIP, `source.zip` (`git archive` of the commit),
  `ctest-results.xml`, `ctest-log.txt`, `REPORT.md` (commit, run link, pass
  counts, SHA-256s) and `docs/` (this checklist, PARALLEL_WORK.md,
  MODULE_STATUS.md) to `builds/<branch>/<UTC time>-<sha>/`, and replaces
  `latest/<branch>/`. It then lists both folders on Hugging Face and fails if
  any file is missing or the wrong size. It refuses to publish if the JUnit
  results show a failure or no tests. Untick "publish" when starting the run
  to skip the upload. The owner's `huggingface-sync.yml` connection test on
  `main` is unchanged.
  Approved by the owner 2026-12-14. First live run
  [49190736927](https://github.com/newuser52999/MTBStudioX-Pro/actions/runs/49190736927)
  on 48e7f31: full suite 181/181, then 5 files verified in
  `builds/claude-physics-development/20261214-0123-48e7f31/` and `latest/`.
  Follow-up: each build is versioned `YYYY.MM.DD.<run number>` and goes to
  `builds/<branch>/v<version>-<sha>/`, which is never overwritten (the job
  refuses if it exists); only the branch's own `latest/` is replaced.
  `manifest.json` gives product, version, branch, commit, UTC time, run,
  test counts and each file's bytes and SHA-256. Before uploading, every file
  and every ZIP member is scanned for the HF_TOKEN value and for token or
  private-key shapes; any hit stops the upload and names only the file.
  `gemini-development` can now publish too, into its own branch folder.

- [x] Build version in the executable (Claude, packaging): new
  `Source/AppShell/version.rc.in` gives `MTBStudioX Pro.exe` a Windows
  VERSIONINFO (Properties > Details: product, version, commit, copyright).
  CMake options `MTB_BUILD_VERSION` (four numbers, each up to 65535; local
  builds stay 0.0.0.0) and `MTB_BUILD_COMMIT` are validated at configure
  time. The full-regression workflow picks `YYYY.M.D.<run number>`, passes it
  to CMake, checks the built EXE's FileVersion matches, and hands the same
  version to the Hugging Face publish job. Checked locally: CMake accepts and
  rejects the right values, and MinGW windres compiles the generated file.
  Done when a full-regression run passes the EXE version check.
  Verified in run [49192263164](https://github.com/newuser52999/MTBStudioX-Pro/actions/runs/49192263164)
  on 72f0f6c: the EXE reported FileVersion and ProductVersion 2026.12.14.98
  with its commit, the full suite passed 181/181, and the build was published
  and verified in `builds/claude-physics-development/v2026.12.14.98-72f0f6c/`.
- [x] No Visual C++ Redistributable needed (Claude, packaging): CMake option
  `MTB_STATIC_RUNTIME` (ON) links the MSVC runtime into `MTBStudioX Pro.exe`
  only; tests keep the DLL runtime. The full-regression workflow checks the
  EXE's imports with dumpbin. Run
  [49193482388](https://github.com/newuser52999/MTBStudioX-Pro/actions/runs/49193482388)
  on 08af33a: imports USER32, GDI32, SHELL32, ole32, dxgi, d3d12, COMDLG32,
  D3DCOMPILER_47, KERNEL32, MFPlat, MFReadWrite and MSIMG32 only (all ship
  with Windows 10/11; Media Foundation needs the Media Feature Pack on N
  editions); full suite 181/181; published as `v2026.12.14.99-08af33a` with
  a `README.txt` in the ZIP.
- [x] Crash reports testers can send (Claude, app shell): on a crash,
  `MTBStudioX Pro.exe` now writes `crash-<UTC time>-<version>.txt` (version,
  commit, exception name, faulting module+offset, access address, thread)
  and a minidump with the same name to `%LOCALAPPDATA%\MTBStudioX Pro\crashes`
  (temp folder if that is unavailable). The old temp log line now points at
  the report. Text and names come from new `Source/AppShell/crash_report.hpp`;
  CMake passes the build version and commit in and links dbghelp. New
  `crash_report_test` (CMake and smoke) passed under sanitizers; main.cpp
  passed a MinGW C++17 syntax check. Verified on Windows at 0e571d9: smoke
  86/86, full suite
  [182/182](https://github.com/newuser52999/MTBStudioX-Pro/actions/runs/49194256256),
  EXE 2026.12.14.100 now imports dbghelp.dll (ships with Windows) and still
  no runtime DLLs; published as `v2026.12.14.100-0e571d9`.
  - [ ] Hardware: no deliberate crash path exists; when a tester hits one,
    check the two files appear and the .dmp opens in Visual Studio with the
    PDB from the same build version.
  Deliberate crash path (Claude): `MTBStudioX Pro.exe --crash-self-test`
  now crashes on purpose with a real access violation inside the EXE, right
  after the crash handler is installed and before any window opens. Only the
  exact whole argument counts (`wants_self_test` in
  `Source/AppShell/crash_report.hpp`); near misses, other casing, `=1` or the
  text inside a quoted path start normally. New
  `WindowsNext/tools/check_crash_self_test.ps1` runs it with LOCALAPPDATA in a
  temporary folder and requires exit code 0xC0000005, exactly one `.txt` and
  one `.dmp` with the same `crash-<time>-<version>` name, the report lines
  Version (this build's), access violation, `MTBStudioX Pro.exe+0x...`,
  writing 0x0 and Thread, and a dump starting `MDMP`. The fast build runs it
  on every push (version 0.0.0.0, files kept in the diagnostics artifact) and
  the full-regression workflow runs it before the tests with the stamped
  version (files never reach the release folder). New
  `crash_self_test_flag_test` (CMake foreach and smoke) and
  `crash_report_test` passed under address and undefined behavior sanitizers
  and a Linux CMake Release ctest; main.cpp passed a MinGW C++17 syntax check.
  The PowerShell script and the crash itself run only on Windows CI.
  - [x] Windows CI: fast build "Verify crash report and minidump" passes.
    [Fast build](https://github.com/newuser52999/MTBStudioX-Pro/actions/runs/49196881199)
    on 7375e30: exit 0xC0000005, `MTBStudioX Pro.exe+0xFF602`, 71 KB dump.
    [Full regression](https://github.com/newuser52999/MTBStudioX-Pro/actions/runs/49197263485)
    on f6cbccc: report carried version 2026.12.14.101, then 183/183 tests.
    (The first fast build, 7f00f07, crashed correctly but the script cast
    the signed exit code to UInt32; fixed in 7375e30.)
  - [ ] Hardware: open a `.dmp` from the self-test in Visual Studio with the
    matching PDB and confirm the stack shows `mtb_crash_self_test`.
- [x] MEGA copy of verified builds (Claude): the full-regression workflow's
  new `publish-mega` job (after `publish-huggingface`) uploads the same
  scanned release folder to `/MTBStudioX-Pro/builds/<branch>/v<version>-<sha>/`
  in the owner's MEGA account with MEGAcmd and the `MEGA_EMAIL` /
  `MEGA_PASSWORD` secrets (never printed; logs out on exit, as in the owner's
  `mega-connection-test.yml`). Refuses to overwrite an existing folder and
  checks every file name arrived. Done when a full-regression run shows it.
  First attempt failed: `mega-put -q` only queues; fixed in 68f8334. Run
  [49198059852](https://github.com/newuser52999/MTBStudioX-Pro/actions/runs/49198059852):
  full suite 184/184, 7 files verified on Hugging Face and in MEGA
  `/MTBStudioX-Pro/builds/claude-physics-development/v2026.12.14.102-68f8334`.
  (The public MEGA link the owner shared points to a different, empty
  folder `mtbstudiox`.)
- [x] Test registration check (Claude, CMake/CI): new
  `WindowsNext/tools/check_test_registration.py` fails when a
  `Tests/*_test.cpp` file has no CMake target, a registered name has no file,
  a name is listed twice in `foreach(test_name ...)`, or `windows-smoke.yml`
  builds a target CMake does not define. The fast build runs it first on
  every push. Locally: 183 files registered, 87 smoke targets defined; a
  planted unregistered file was caught. ChatGPT/Gemini: run
  `python WindowsNext/tools/check_test_registration.py` before handing over
  new tests.
- [x] Build version in the window title (Claude, app shell): the main window
  title is now "MTBStudioX Pro <version> - ..." ("development build" for a
  local 0.0.0.0 build) at startup and after choosing an engine, through new
  `Source/AppShell/build_info.hpp`. The fast build's launch check now also
  requires that title. New `build_info_test` (CMake and smoke) passed under
  sanitizers; main.cpp MinGW C++17 syntax check passed. Windows: smoke
  88/88 at 9f9e55c; fast build 49198177057 at 5a74037 launched the app from
  `build-next\MTBStudioX Ünïcode 测试` (spaces and non-English characters)
  with title "MTBStudioX Pro development build - Configuration Prototype".
- [x] Debug symbols published with each verified build (Claude, packaging):
  the full-regression build job saves `MTBStudioX Pro.pdb`; the publish job
  adds `MTBStudioX-Pro-symbols.zip` (with checksum in REPORT.md and
  manifest.json) beside the user ZIP on Hugging Face and MEGA, so a crash
  dump from a tester can be read against the PDB of the same version. The
  user download is unchanged. Dry run of the assemble step passed locally.
  Published in run 49198059852 (7 files incl. the symbols ZIP).
- [x] Release notes per published build (Claude, publishing): the publish
  job reads the previous verified build's commit from Hugging Face
  `latest/<branch>/manifest.json`, writes `CHANGES.txt` (commits since then,
  merges left out; the last 30 when there is no earlier build or its commit
  is not in this history) and adds a "Changes since <version>" section to
  REPORT.md. CHANGES.txt is checksummed in manifest.json and scanned like
  every other file. Dry runs of all three cases passed locally. Verified in
  run [49198967403](https://github.com/newuser52999/MTBStudioX-Pro/actions/runs/49198967403):
  `v2026.12.14.103-636705b` REPORT.md lists "Changes since 2026.12.14.102
  (68f8334)"; full suite 184/184; Hugging Face and MEGA uploads verified.
- [x] Fast build for ChatGPT's branches (Claude, CI): `windows-next.yml` now
  also runs on pushes to `codex/**`, so Codex changes get the Windows compile,
  test-registration check, GUI launch (from a non-English folder) and crash
  self-test. GitHub uses the workflow file of the pushed branch, so this
  applies once `codex/windows-integrated` merges `claude-physics-development`.
- [x] Versioned download names (Claude, packaging): published files are now
  `MTBStudioX-Pro-<version>-x64.zip` and `MTBStudioX-Pro-<version>-symbols.zip`,
  so two downloads never share a name. Tools reading `latest/<branch>/`
  should take the file names from `manifest.json` ("files"). Dry run passed.
  Live in run [49199685919](https://github.com/newuser52999/MTBStudioX-Pro/actions/runs/49199685919): `MTBStudioX-Pro-2026.12.14.104-x64.zip`.
- [x] Starts on Windows N without the Media Feature Pack (Claude, build
  repair): the EXE imported MFPlat.DLL and MFReadWrite.dll directly, so on N
  editions without Media Foundation it would not start at all. Both are now
  delay-loaded (`/DELAYLOAD`, delayimp) and new
  `Source/Core/media_foundation_runtime.hpp` (`media_foundation_available()`,
  LoadLibraryEx from System32, cached) guards every entry: the MFStartup
  calls in `AppShell/windows_timeline_media_source.hpp`,
  `Core/windows_video_reader.hpp` (also `WindowsVideoReader::open`),
  `Core/windows_soundtrack.hpp` and `Core/windows_video_preview.hpp`. Without
  Media Foundation those return "failed" as they already could, so video and
  MP4 import report unavailable instead of crashing. The full-regression
  workflow's dumpbin check now requires both DLLs in the delay-load list and
  not in the direct imports. New `media_foundation_runtime_test` (Windows
  only; CMake and smoke). MinGW syntax checks passed; the video sync and
  viewport tests still pass under sanitizers.
  ChatGPT: the three Core media headers got only this one-line guard each
  (a build repair); please keep the guard if you rework them.
  Verified in run [49200885509](https://github.com/newuser52999/MTBStudioX-Pro/actions/runs/49200885509)
  at 4b2e2f1: delay-loaded MFPlat.DLL and MFReadWrite.dll, direct imports
  without them; full suite 185/185; published as `v2026.12.14.106-4b2e2f1`.
  - [ ] Hardware: on a Windows N PC without the Media Feature Pack, the app
    starts and video import reports that it is unavailable.
- [x] Clean shutdown check (Claude, CI): the fast build's GUI launch now
  fails if, after closing the main window, the app does not exit within
  10 seconds, exits with a non-zero code, or writes a crash report
  (checks shutdown order such as viewport cleanup before COM shutdown).
  It found a real crash: closing the app ended in an access violation
  (0xC0000005) at `MTBStudioX Pro.exe+0x2A0F48`, which the linker map of that
  build resolves to the exit-time destructor of the global
  `wasapi_audio_backend`: its `IMMDeviceEnumerator` was released after
  `CoUninitialize`. Fix: `WindowsWasapiBackend::close()` (Core audio helper,
  one line, a build repair; `open()` recreates the enumerator) also releases
  the enumerator, and `wWinMain` closes the backend before `CoUninitialize`.
  The crash report, crash-report CI capture and map lookup all worked as
  designed on this real crash. Verified fixed in fast build
  [49202338420](https://github.com/newuser52999/MTBStudioX-Pro/actions/runs/49202338420)
  at df22678: "Exit code after closing: '0'", no crash report.
- [x] Crash triage tool (Claude): `WindowsNext/tools/resolve_crash.py
  <crash-....txt> "<MTBStudioX Pro.map>"` prints the function behind a crash
  report's module+offset, using the linker map from the same build (fast
  build artifact). Checked on the real shutdown crash above: it names
  `??__Fwasapi_audio_backend@@YAXXZ + 0x78 (main.obj)`.
- [x] Window self-test (Claude, app shell + CI): `MTBStudioX Pro.exe
  --window-self-test` opens the platformer play window, the Survival Horror
  play window and the character builder in turn (about 0.75 s each), closes
  each (checking its handle is cleared on WM_DESTROY), closes the main window
  and exits 0, or 3 if a step failed; the step log goes to
  `%TEMP%\MTBStudioX-window-self-test.txt`. The fast build runs it and fails
  on a non-zero exit, a timeout or any crash report. Step order and
  bookkeeping in new `Source/AppShell/window_self_test.hpp`; `crash::has_flag`
  now parses both self-test flags. New `window_self_test_test` (CMake and
  smoke); it, crash_self_test_flag and crash_report passed under sanitizers;
  main.cpp MinGW syntax check passed; layout 190 controls, 0 problems.
  Windows: fast build [49202710596](https://github.com/newuser52999/MTBStudioX-Pro/actions/runs/49202710596)
  at 67500ab, all 7 steps ok, exit code 0, no crash report.
  Extended at 85468b0 with two steps that tick the fighting preview box,
  check the match advanced on the 10 ms input timer (walking, knockback and
  facing run there) and untick it: all 9 steps ok on Windows, exit code 0.
  Extended at 8b4c1fe: create a never-saved platformer project, add ground
  and a start point through the stage editor's own fields and buttons, undo
  and redo the start point, play the project's own stage (its checkpoint,
  not the test level) and close it: all 15 steps ok on Windows, exit code 0,
  clean shutdown. The editor's buttons are now exercised on every push; the
  hardware checks still cover how it feels with mouse, keyboard and pad.
  At 57fe43b one more step selects the ground, nudges it one 16-unit grid
  step, snaps (no change), duplicates it and undoes the duplicate, checking
  each result: 16 steps, all ok on Windows. At c4549e1 the Play button is
  checked to follow the project's engine (a Survival Horror project opens its
  own level, not the platformer): 18 steps, all ok on Windows.
  At 0bae3fc the self-test also saves the stage it built through Save
  Project into a temp folder with spaces and non-English characters (new
  `save_without_dialog`, like the existing `open_without_dialog`), and later
  reopens it through Open Project, checking engine, ground position and start
  point: 20 steps, all ok on Windows; the folder is removed on exit.
  At a268c6b: after reopening, the ground is nudged, the one-minute recovery
  checkpoint is taken, the ground is nudged again, and Recover Autosave
  brings back the checkpoint's position; Save Project then clears the
  recovered state so closing asks nothing: 22 steps, all ok on Windows.
  At ff9f0f6 the timeline joins: with `MTB_SELF_TEST_MP4` (CI sets it to
  the colour fixture), the self-test adds the MP4 through "Add video to
  timeline" (new `video_without_dialog`), presses Play, and a tick later
  requires the viewport to show video and the playhead to have moved, then
  Stop: 25 steps, all ok on Windows. This also runs on every published build.
  Then (fb7d8bb) it seeks to 500 ms with the Seek button, splits the clip,
  selects the new half in the clip list, removes it, and requires the first
  half to still preview video at 100 ms: 26 steps, all ok on Windows.
- [x] Long file paths (Claude, packaging): new
  `Source/AppShell/app.manifest` (long-path awareness only; no DPI or visual
  style changes) is merged into the EXE by the MSVC linker, so project and
  asset paths over 260 characters work where Windows' LongPathsEnabled is on.
  The full-regression workflow extracts the embedded manifest with mt.exe and
  requires `longPathAware` true. Verified in run
  [49204015173](https://github.com/newuser52999/MTBStudioX-Pro/actions/runs/49204015173)
  at 622523f (manifest check passed, full suite 187/187, app launched,
  window self-test and clean shutdown passed in the fast build); published
  as `v2026.12.14.108-622523f` with `docs/HARDWARE_CHECKS.md`.
- [x] Crash folder kept small (Claude, app shell): at start-up the app keeps
  only the newest 20 crashes (report and dump together) in
  `%LOCALAPPDATA%\MTBStudioX Pro\crashes`, deleting only files named like its
  own `crash-<UTC time>-...txt/.dmp`. Logic in `crash::crash_files_to_prune`
  (`Source/AppShell/crash_report.hpp`); the folder lookup is shared with the
  crash handler. New `crash_prune_test` (CMake and smoke) passed under
  sanitizers with the other crash and self-test tests; main.cpp MinGW syntax
  check passed. Windows: smoke 92/92 and fast build at f9f697d (launch, window
  self-test and clean shutdown all passed with the start-up prune in place).
- [x] Published builds pass the scripted run (Claude, CI): the full-regression
  workflow now runs `--window-self-test` on the very executable it then
  publishes (after the full suite, before the upload jobs), so a build on
  Hugging Face and MEGA has itself opened every window, built, saved,
  reopened and recovered a stage, and shut down cleanly. First run
  [49222204321](https://github.com/newuser52999/MTBStudioX-Pro/actions/runs/49222204321):
  all self-test steps passed, full suite 188/188, published as
  `v2026.12.14.111-a5e39f0`.
- [x] Published download tested as a user gets it (Claude, CI): new
  `test-download` job in the full-regression workflow, on a fresh Windows
  machine after publishing: downloads `manifest.json` and the x64 ZIP from
  the build's own Hugging Face folder, checks version, commit and SHA-256,
  extracts to a folder with spaces and non-English characters, checks the
  EXE's version, runs the full `--window-self-test` (with the timeline MP4)
  and the crash-report check on the downloaded copy. Checked by hand from
  Linux on `v2026.12.14.114-4d5c3e1`: all 6 files match manifest.json; the
  EXE is x64 GUI, FileVersion 2026.12.14.114 with its commit, imports no
  C++ runtime DLLs, delay-loads MFPlat/MFReadWrite, has longPathAware; it is
  not code-signed, so SmartScreen warns on first run.
  First run [49232477936](https://github.com/newuser52999/MTBStudioX-Pro/actions/runs/49232477936):
  downloaded `MTBStudioX-Pro-2026.12.14.115-x64.zip` from Hugging Face,
  SHA-256 matched, all 27 self-test steps ok on the downloaded copy, crash
  report and minidump written; full suite passed before publishing.

## Voice Generator (free providers only)

- [ ] Windows built-in voices (Claude): owner's rule recorded in
  `WindowsNext/docs/VOICE_PROVIDERS.md` and PARALLEL_WORK.md: free providers
  only (Windows voices, Kokoro, Piper); no paid or API-key services. New
  `Source/AppShell/windows_speech_provider.hpp` (SAPI 5, offline): lists the
  installed voices, speaks a line with the default or a chosen voice to a
  22.05 kHz 16-bit mono WAV, never parses the text as markup, refuses an
  unknown voice instead of substituting one. It plugs into
  `SpeechGenerationService` as the local provider (LocalOnly). New
  `windows_speech_provider_test` (Windows only; CMake and smoke) passed on
  Windows at a1cea8c (1.45 s). Dialogue panel: new voice list (313, Windows
  default plus every installed voice) and "Speak selected line" (314), which
  speaks the selected line and plays it as a preview (PlaySound, async);
  the status line gives its length. Window self-test step "speak a dialogue
  line with a Windows voice" (skipped where no voices are installed).
  Layout 203 controls, 0 problems. Verified on Windows (fast build at
  6f213e0): "2 Windows voice(s)", "Spoke line 1 (2.4 s)." through the panel's
  button, played with PlaySound. Next: keep the spoken line in the project
  as an audio asset and link it to the line (`voice_asset_id`).
  - [ ] Hardware: pick two different voices and speak a line with each.
  Kept in the project (Claude): "Speak selected line" now also stores the
  take, when the project has been saved, as an audio asset under the
  project's `Assets/voice_line_<line>_<asset>.wav` (hash written the way
  project loading checks it) and links the line's `voice_asset_id` to it;
  all or nothing, never overwrites a file, a new take relinks and keeps the
  old file. New `Source/AppShell/dialogue_voice.hpp` and
  `dialogue_voice_test` (Windows: refusals leave nothing, keep, relink,
  existing file refused, voice line player accepts it, save and reopen with
  asset checks).

## Studio GUI (owner's concepts, gui-preview branch)

- [ ] Studio layout (Claude, app shell), ON HOLD: the owner said these are the
  wrong reference images, so the layout is off by default (classic window as
  before) and only reachable from View > Studio layout until the right GUI
  designs are shared. It was built from `docs/gui-preview` on the gui-preview branch: a
  workspace list on the left (Dashboard plus one page per panel), one page
  at a time in the middle under the settings header, and an inspector on the
  right (page, project, engine, file, stage objects, timeline clips, dialogue
  lines, build version; refreshed each second). The Dashboard shows a tile
  per studio page with a line on what it holds. Default window
  1186 x 900; the inspector drops out when the window is too narrow. Every
  panel's controls are unchanged, only placed per page; the classic single
  scrolling window stays under View > Studio layout (unticked). Geometry and
  page logic in new `Source/AppShell/studio_layout.hpp`, tested by new
  `studio_layout_test` (CMake and smoke). Window self-test step "studio
  layout: every workspace page shows its own panel" clicks every page and,
  with `MTB_SELF_TEST_SCREENSHOTS`, saves a screenshot of each (the fast
  build keeps them in its diagnostics artifact). Layout check 203 controls,
  0 problems; main.cpp MinGW syntax check passed.


### Hazard damage in play mode (Claude, 2026-12-17)
- [x] Fixed in `Source/Core/stage_play.hpp`: the stage editor's "Damage a
  second" setting was ignored in play; every hazard took 25 health per hit.
  A hit now takes the set rate times the 0.75 s pause between hits, and
  overlapping hazards add up. A hazard left at the default 25 therefore takes
  18.75 per hit instead of 25, the built-in test level's spikes included.
  - New `stage_play_hazard_test` (CMake and smoke list); it failed before the
    fix. Run on Linux with ASan/UBSan, C++17 and C++20, together with the
    stage_play, heal, pickup, recovery, play_input_map, stage_generation,
    stage_object_editor and window_self_test suites: all pass.
  - [ ] Windows PC: in the stage editor give two hazards 5 and 100 damage a
    second, play the stage and check the weak one costs about 4 health a touch
    and the strong one about 75.
- [x] Editor self-test (`Source/Editor/workspaces.cpp`): on e66789a the Qt editor
  check failed once in Voice Studio and passed on its twin run. The test gave
  Windows speech only about 6 seconds. It now waits up to 60 seconds, ends at
  once on a reported failure, and logs how long speech took.

### Start points and respawning in play mode (Claude, 2026-12-17)
- [x] Fixed in `Source/Core/stage_play.hpp`, three faults that left the player
  dying over and over, or the stage unplayable:
  - A start point with its feet inside a one-way platform passed the editor's
    check, then dropped the player through it on every respawn. The same
    happened half a pixel into solid ground, which the editors refuse but a
    generated stage or project file can hold. The player now stands on top.
  - Lifts stayed where they were after a death, so a start point on a lift came
    back over empty air. Lifts now return to their place in the stage during the
    fade (`reset_platform` in `stage_objects.hpp`). This also brings back a lift
    that only goes one way; the editor does not make those, a file can.
  - With no start point, as in every stage built in the Qt editor (it had no
    control for adding one then; see the next section), play began on top of the
    ceiling, in spikes, or was refused when the ground was on the right or at
    y 0 and above. It now begins on the leftmost ground with room for the
    player, passing over ceilings, ledges and tall walls, and uses a lift only
    when nothing else will do. Stages wholly above y 0 or left of x 0 load too.
    (The first version, 96654fe, chose the lowest ground and could start a
    generated Hills stage in a dip half way along.)
  - The Qt editor's self-test now hops when a step blocks its run, since play
    begins at the left end and not on the highest ground. The same sequence,
    run on Linux without Qt, passes on 1,200 generated stages.
  - New `stage_play_start_test` (CMake and smoke list); the old code fails it in
    all three parts. Run on Linux with ASan/UBSan, C++17 and C++20, with the 66
    other stage, platformer, survival, fighting and play tests that build there:
    all pass. Three that need Windows headers run in CI.
  - [ ] Windows PC: the lift and Qt play test lines in `HARDWARE_CHECKS.md` section 2.

### Start points in the Qt editor (Claude, 2026-12-17)
- [x] Stage Studio in the Qt editor could not add a start point, so every stage
  built there began at the leftmost ground and had no place to come back to
  further on. It now has **+ Start point**, **Begin here**, Remove, undo and
  dragging a flag in the view (`workspaces.cpp`, `editor_views.cpp`).
  - A dropped start point stands on the ground there, moved clear of walls. It is
    refused in closed doors, breakables and hazards, and off the stage. The rules
    are `stand_start_point` and `next_start_place` in
    `AppShell/stage_object_editor.hpp`, free of Qt, so the native editor can use
    them as well.
  - The play test's message names the start point (S1) when one is the problem;
    it used to call it an object.
  - New `stage_start_point_place_test` (CMake and smoke list): 4,800 random drops
    on 600 generated stages; every accepted place can be played. Run on Linux
    with ASan/UBSan, C++17 and C++20, with the other stage suites that build there.
  - The whole Qt editor was built on Linux (Qt 6.4.2, ASan/UBSan, image loading
    stubbed) and its self-test passes, with new steps that add, drag, play from
    and remove start points through mouse events. `QT_EDITOR.md` says how.
  - [ ] Windows PC: the start point line in `HARDWARE_CHECKS.md` section 2.
  - Next: the Qt editor can add objects but not move or resize them, or add
    ground, doors and breakables one at a time. Done below.

### Moving, resizing and adding objects in the Qt editor (Claude, 2026-12-18)
- [x] Stage Studio in the Qt editor now has **+ Ground**, **+ Door** and
  **+ Breakable**, and objects can be dragged in the view and resized by a
  handle at the selected object's lower right corner (`editor_views.cpp`,
  `workspaces.cpp`). The view shows the drop green or red before it is let go.
  - Rules, free of Qt, in `AppShell/stage_object_editor.hpp`: `place_object`
    moves and resizes an object (a lift's path moves with it, list order and
    settings kept) and refuses a drop that brings a new problem: solid inside
    other ground, a wall, closed door, breakable or hazard over a start point,
    ground pulled from under a start point, sizes under 4 units or bad numbers.
    `free_place` finds where a new object of each kind goes.
  - New `stage_object_place_test` (CMake and smoke list): fixed cases for every
    refusal, then 6,000 random drops and resizes and 3,600 added objects on 600
    generated stages; every accepted one still plays from the same start, and
    every refused one changes nothing. ASan/UBSan, C++17 and C++20, with
    stage_object_editor, stage_start_point_place, stage_start_point_blocked,
    stage_play_start and stage_edit_history_edge: all pass.
  - The Qt editor was built on Linux (Qt 6.4.2, ASan/UBSan, image loading
    stubbed) and its self-test passes, with a new step that adds ground, a door
    and a breakable, drags and resizes the ground with mouse events, has a drop
    into the stage's ground refused, and undoes it all.
  - [ ] Windows PC: the new Qt object line in `HARDWARE_CHECKS.md` section 2.
  - [x] Dragging a lift's end point and a door's key (Claude, 2026-12-18).
    Select a lift and its far end shows as a dashed box with a round grip;
    select a door and a gold grip above it can be dropped on a pickup to lock
    the door to it (`editor_views.cpp/.hpp`, `workspaces.cpp`). Undo covers both.
    - Rules in `AppShell/stage_object_editor.hpp`: `place_lift_end` refuses a
      platform that does not move, an end where it starts, bad numbers, and a
      path through ground it did not already cross (judged exactly by a swept
      box, so diagonals and corners count, edges that only touch do not).
      `set_door_key` takes only a pickup, key 0 unlocks, and a door saved open
      over a start point is not closed on it. `pickup_at` finds the drop target.
    - New `stage_lift_key_drag_test` (CMake and smoke list): fixed cases for
      every refusal, the sweep against dense sampling over 20,000 random boxes
      (none missed), a lift ridden to its new end and back, and 6,000 random
      ends and 1,800 key drops on 300 generated stages: accepted paths cross no
      new ground and still play; refused ones change nothing. ASan/UBSan, C++17
      and C++20, with stage_object_place, stage_object_editor,
      stage_edit_history_edge, stage_start_point_place/blocked and
      stage_play_start: all pass.
    - Qt editor built on Linux (Qt 6.4.2, ASan/UBSan, image loading stubbed);
      self-test RESULT PASS with a new step that drags a lift's end with mouse
      events, has a drag into the ground refused, drags a door's key onto a
      pickup and drops it on empty sky (key kept), then undoes it all.
    - [ ] Windows PC: the new lift and key line in `HARDWARE_CHECKS.md` section 2.
  - Next: the same handles in the native stage editor (`main.cpp`).
  - [x] Same rules in the native stage editor (Claude, 2026-12-18). Its number
    fields and buttons (Add, Apply, nudge, snap, duplicate) changed objects with
    no checks, so one Apply could put a wall over the start point or pull the
    ground from under it. They now go through `checked_edit` and its wrappers
    `edit_object`, `add_object_checked`, `move_object_checked` and
    `duplicate_object_checked` in `AppShell/stage_object_editor.hpp`, and a
    refusal says why ("Not changed: it would cover a start point."). A problem
    an object already had is not held against it, so an old broken stage can
    still be fixed one object at a time; no new kind is made. Apply now keeps
    the object's place in the list (before, it moved to the end). Wired in
    `main.cpp`; start point fields are unchanged.
    - New `stage_object_checked_edit_test` (CMake and smoke list): fixed cases
      for every refusal and the old-problem rule (lift paths too), then 4,800
      random edits on 400 generated stages; accepted ones still play from the
      same start, refused ones change nothing. ASan/UBSan C++17 and C++20, with
      stage_object_editor, stage_object_place and stage_lift_key_drag: all pass.
      `main.cpp` passed a MinGW g++ 13 C++20 `-fsyntax-only` check.
    - The first push (8fe9a02) failed the fast build's window self-test with a
      stack overflow: its autosave step nudged the ground right until the start
      point at x 20 had nothing below it, the new rule refused, and the refusal's
      message box let the timer run the same step again inside it, without end.
      The step now nudges left (x 0, then -16), and during the self-test a
      refusal is written to the log instead of shown in a box.
    - [ ] Windows PC: the new stage object fields line in `HARDWARE_CHECKS.md`
      section 5.
    - [x] Drag handles in the native window (Claude, 2026-12-18). A new
      **Stage view** button (id 315, beside Clear whole stage) opens the
      project's stage in its own GDI tool window (`AppShell/stage_view_window.hpp`,
      double-buffered) where objects move, the corner resizes, a lift's end and
      a door's key are dragged and start points stand where let go, as in the
      Qt view. The drop shows green or red while held. What a press picks up
      and what a drop does are Win32-free in `AppShell/stage_view_drag.hpp`
      (fit, hit order, drag distance, whole-unit moves) and go through
      `place_object`, `place_lift_end`, `set_door_key` and `stand_start_point`.
      `main.cpp` records each taken drop as one undo step, refreshes the list
      and keeps selection in step both ways; a refusal shows in the view.
      - New `stage_view_drag_test` (CMake and smoke list): fit and round trip,
        hit order (start point, grips only when selected, corner, topmost
        body), click without drag changes nothing, each refusal by name, then
        about 3,300 random screen drags on 250 generated stages with a lift,
        door and pickup: every taken drop was shown green and still plays,
        every refused one was shown red and changed nothing. ASan/UBSan C++17,
        C++20 `-Werror`, with stage_object_place, stage_lift_key_drag,
        stage_object_checked_edit and stage_object_editor: all pass.
      - `main.cpp` passed a MinGW g++ 13 C++20 `-Wall -Wextra -fsyntax-only`
        check. The window self-test's EditGround step now opens the view,
        drags the ground down (refused: start point would float), 16 units
        left (taken, one undo step) and undoes it; it runs in CI.
        The first push (6f753bf) failed that step: it dragged the ground only
        120 units down, which the rules rightly take (a start point may stand
        up to four player heights above ground). It now drags 300. The
        second (1f98545) then failed the left drag: on CI's smaller view one
        pixel is more than a stage unit, so 16 units became 17. The step now
        checks the exact whole units the view rounds the sent pixels to,
        and the ground's height as the step's earlier Snap left it (304,
        not 300). The step logs the view's size, scale and what moved.
      - [ ] Windows PC: the Stage view line in `HARDWARE_CHECKS.md` section 5.

### Lifts going up in play mode (Claude, 2026-12-17)
- [x] Fixed in `Source/Core/stage_physics_bridge.hpp`, two defects found by
  riding lifts at different speeds in a test:
  - A lift going up at 60 px a second or faster (40 still held) lost its rider, who fell
    through it; the same when dropping onto one. From 20 px a second the
    rider kept coming loose from it. Landing is now judged against how far the
    platform itself went up in that step.
  - A slow lift pushed its rider through a solid ceiling. The ceiling now holds
    the rider and the lift, a one-way platform, goes on without them.
  - New `stage_play_lift_test` (CMake and smoke list): eight speeds from 10 to
    1000 px a second, landing, jumping off, ceilings, a tight fit under a
    ceiling, and jumping up through a lift. The old code fails it.
  - Run on Linux with ASan/UBSan, C++17 and C++20, and the
    stage, platformer, survival, fighting and play suites that build there: all
    pass. The six that need Windows headers run in CI.
  - [ ] Windows PC: the lift line in `HARDWARE_CHECKS.md` section 2.

- [x] A saved lift whose path ends where it starts stopped the whole stage: every
  step failed and the play window restarted it without end. The editor refuses
  such a lift, but a project file can hold one. It now stands still
  (`stage_objects.hpp`); new case in `stage_play_lift_test`, which fails on the
  old code. Linux ASan/UBSan, C++17 and C++20.

- [x] A physics provider that throws (Claude, 2026-12-18). Every
  `PhysicsBridge` call turned a provider exception into a refusal except two:
  carrying a lift's riders (`advance_platforms_with_passengers`) and letting
  go of a provider (`select(None)`). An exception from either went up through
  `StagePlay::update` into the play window's timer procedure. Both now refuse
  or finish like the rest (`Source/Core/stage_physics_bridge.hpp`).
  - Carrying is now all or nothing: before, a rider who could not be moved
    stayed a frame behind the lift, which had already moved, and every later
    frame kept that gap. Now the lifts go back and riders already moved are
    put back, so a refused frame changes nothing.
  - New `physics_provider_exception_test` (CMake foreach list and smoke list):
    a throwing position write during a carry, a throwing clear on release and
    on reset, throws from every other callback, a platformer character that
    plays on after a refused carry, and two riders where the second is
    refused. The old header fails it (the carry exception escapes).
  - Run on Linux: the new test with g++ C++17 and C++20 ASan/UBSan
    `-UNDEBUG`; stage_physics_bridge, stage_physics_basic,
    physics_character_cancel, platformer_physics_character,
    survival_physics_character, fighting_physics_runtime, survival_bridge_motion,
    stage_character_health and all twelve stage_play / platformer / lift suites
    under ASan/UBSan; Linux CMake Release build and ctest of the new target.
  - Nothing new for a Windows PC: BasicPhysics never throws, so play feels
    the same. The MTBX, PhysX or external provider, once connected, is what
    this protects.

- [x] Landing pushed a body into a ceiling (Claude, 2026-12-18). Found by a
  random search of riding lifts into ceilings: a lift that stopped just under
  a ceiling left the rider held at the ceiling with its feet up to 1 px inside
  the lift, and the next frame's landing tolerance snapped them up into the
  ceiling, where nothing pushed them out again (they could walk through it).
  Only a rising lift checked for a solid overhead; now any landing that lifts
  the body does (`Source/Core/stage_physics_bridge.hpp`). With no room
  overhead the body does not stand on the lift, as with a rising one.
  - New `stage_ceiling_landing_test` (CMake foreach list and smoke list): the
    stopped lift case (fails on the old header), the same landing with room
    overhead still landing, a fit tight only by rounding, 60,000 seeded random
    moves through solids and one-way platforms never ending inside a solid,
    and 3,000 seeded lift rides into random ceilings in `StagePlay::step`'s
    order never leaving the rider inside one.
  - Run on Linux: the new test with g++ C++17 ASan/UBSan `-UNDEBUG` and C++20
    `-O2`; stage_play_lift, stage_physics_bridge, stage_physics_basic,
    physics_provider_exception, stage_play, stage_play_recovery,
    platformer_physics_character, physics_character_cancel,
    survival_physics_character, fighting_physics_runtime,
    survival_bridge_motion and stage_character_health under C++20 ASan/UBSan;
    Linux CMake Release build and ctest of the new target.
  - [ ] Windows PC: the lift line in `HARDWARE_CHECKS.md` section 2, plus a
    lift that stops under a low ceiling: the player never ends up inside it.

### SIM MAKE: PR 91 and the single-transaction branch (Claude, 2026-12-17)
- [x] Reviewed and merged `codex/sim-make-single-transaction-20261217` (9e8b8fc),
  which contains PR 91 (0e2e6fc). One staged copy of the city now covers
  departures and movement, and a route is planned once per line per frame.
  - Their red CI was the old `VoiceLinePlayer::bind` compile error, fixed here
    since; their own tests had therefore never run on those commits.
  - Old and new code gave identical results over 80,000 random frames in 400
    cities, 2,453 of them refused.
  - Speed, g++ -O2, median of 15 runs: 100 lines and 450 vehicles 1.37 to
    1.15 ms a frame; heavy departures (3,900 vehicles) 62 to 26 ms.
  - The case it protects against, movement failing after a departure, cannot be
    reached through today's public API, so no test shows it. The new tests also
    pass on the old code; they guard behaviour, not a fixed bug.
  - `sim_make_runtime_test` gains PR 33's checks and a refused frame that must
    change nothing. It and `transport_transit_test` now run in the smoke build.
  - Do not merge PR 33 (`sim-make-frame-atomicity`): replaced by this, and its old
    copy of `transport_transit.hpp` would undo the fix for resuming a line.
- [x] Two problems found in that review, fixed in `transport_world.hpp` and
  `transport_transit.hpp` (Claude):
  - Every moving vehicle searched every road each frame. Roads and stops are now
    looked up in sorted lists. Moving the vehicles of 100 lines on 2,000 stops
    takes 0.06 ms instead of 0.79; the whole frame 0.68 ms instead of 1.17.
  - Vehicles that had arrived stayed for ever. At 100,000 no line could depart
    and the city stopped for good. A scheduled vehicle now leaves the map the
    frame after it arrives; vehicles added by hand stay. A test city with very
    heavy traffic stopped after 133 frames before; now it ran all 12,000.
  - Same moving vehicles, timetables and refused roads as before over 120,000
    random frames. New cases in `transport_world_test` and
    `sim_make_runtime_test`; five suites with ASan/UBSan, C++17 and C++20.
  - Next cost, for Codex: `find_route` rebuilds its road graph for each departure.

### Owner's master handoff, sections 1 to 18 (Claude, 2026-12-17)
- [x] Read with issue 14 and the six-stream handoff. Requirements stay in
  `CLAUDE_MASTER_RECOVERY_20261218.md` on `codex/claude-master-recovery-20261218`;
  PR 92's `INTEGRATION_20261218.md` records what is built and what is not wired.
- Searched the sources of the PR 92 reconcile branch (e05e5b4) for required items.
  Nothing found under these names, so recover the owner's originals first:
  - [ ] MUIIM, the universal input manager. Today: `play_input_map.hpp`,
    `input_mapping.hpp` and `windows_gamepad.hpp`.
  - [ ] MUNMM, the networking and multiplayer manager: no networking code.
  - [ ] The universal testing lab.
  - [ ] AAA Racing: the editor lists it as planned; no engine in Core.
  - [ ] AAA FPS: modules only; no registry entry or playable level.
  - [ ] MTBX cloth, soft body and vehicle physics.
- [ ] The feature-by-feature audit the handoff asks for (approved or proposed,
  source, status, toggle, tests) has not been done. This was a name search only.

### Survival Horror stalker sight (Claude, 2026-12-17)
- [x] Fixed in `Source/Core/survival_play.hpp`: the stalker noticed the player by
  distance alone, so it reacted through walls and the closed cellar door. It now
  needs a clear line to the player within its 5 m range; walls, the bookcase and
  the closed door block it. When the player slips out of sight it walks to where
  it last saw them and waits there, giving up after 6 seconds.
  - New `survival_stalker_sight_test` (CMake and smoke list). The old code fails
    it both at the wall and at the closed door. Run on Linux with ASan/UBSan,
    C++17 and C++20, with survival_play, survival_play_edge,
    survival_bridge_motion, survival_runtime, survival_motion_providers,
    play_input_map and window_self_test: all pass.
  - [ ] Windows PC: see `HARDWARE_CHECKS.md` section 3, stalker line. Also judge
    whether the level is still tense enough; range, speed and the 6 seconds are
    single numbers in `survival_play.hpp`.

### Survival Horror: stuck against a wall (Claude, 2026-12-18)
- [x] Fixed in `Source/Core/survival_collision.hpp` (the scene-fallback solver,
  `MotionProviders`' default and what Survival Horror uses when the physics
  bridge fails): stopping at a wall could round the body an ulp into it, and
  every later move on both axes was then refused, so the player stood frozen
  against the wall for good. In a seeded run 370 of 20,000 wall stops froze.
  A stop now lands exactly on the face; contacts within 1e-7 m count as
  touching, so a grazing body still slides; a body truly inside a solid may
  walk out away from its middle, never deeper.
  - New `survival_wall_contact_test` (CMake foreach list and smoke list):
    20,000 seeded walks into walls on all four sides (end outside, slide along,
    back off), a grazing body, an embedded body walking out, 4,000 inside
    corners, the `MotionProviders` fallback, and thin walls still stopping the
    player. It fails 9 checks on the old header.
  - Tests run on Linux: the new test with g++ C++17 ASan/UBSan `-UNDEBUG` and
    C++20 `-Wpedantic -Wconversion -Werror`; survival_collision, survival_play,
    survival_play_edge, survival_runtime, survival_motion_providers,
    survival_bridge_motion and survival_stalker_sight with ASan/UBSan: all pass.
    The new test and survival_play also through a Linux CMake build and CTest.
  - [ ] Windows PC: nothing new to see in the normal level (it moves through
    the physics bridge); the fix matters only after a bridge fallback.
  - CI at eaa2470: Blueprint C++20, Qt editor and two fast builds green; one
    fast build (push run 50333961461) failed the window self-test step
    "timeline video shows and the playhead moves", unrelated to this change
    (first failure of that step in the branch's recent runs; the same commit
    passed it twice). The step now notes the playhead, whether video was shown
    and the frame width when it fails, so a slow runner can be told from a
    broken picture next time (`main.cpp`).
  Walking out of a wall, follow-up (Claude, 2026-12-25): the "away from its
  middle" rule above looked at each solid alone. A body exactly at a block's
  middle, where four tiles meet, or inside a small block touching a bigger
  one, was held by some solid in every direction and froze for good; walking
  out through a wall made of touching tiles stopped at each inner seam. Now
  the solids in the body's path that touch or overlap form one wall, the body
  may leave away from that wall's middle (either way from exactly on it),
  never deeper, and the wall's own tiles are not faces to stop at. Solids
  outside it stop the body as before.
  - Files: `WindowsNext/Source/Core/survival_collision.hpp`; new
    `WindowsNext/Tests/survival_embedded_escape_test.cpp` (CMake foreach list
    and smoke list): centred in a block, four tiles meeting, two overlapping
    blocks (all eight directions move and get out), a tile seam off the
    middle (near side opens, far side stays shut), a block touching a big
    wall, a tiled wall ahead still stops flush, and 1,500 seeded tiled walls
    with the body inside (no move deeper, none trapped). Fails 9 checks on
    the old header (1,015 of 1,500 seeded bodies trapped).
  - Tests run on Linux with g++ C++17 `-fsanitize=address,undefined -UNDEBUG`:
    the new test, survival_wall_contact, survival_collision,
    survival_bridge_direct, survival_bridge_motion, survival_motion_providers,
    survival_play, survival_play_edge, survival_play_soak, survival_runtime,
    survival_stalker_sight, survival_stalker_give_up, survival_won_input,
    gameplay_runtime_audio and fixed_step_frame_pacing: all pass. C++20
    `-Wpedantic -Wconversion -Wshadow -Werror` syntax check; Linux CMake
    Release build and CTest of the new target; `check_test_registration.py`
    clean (298 files, 205 smoke targets).
  - [ ] Windows PC: nothing new in the normal level (physics bridge); Windows
    CI runs the new smoke target.

### Survival Horror: use after the escape (Claude, 2026-12-18)
- [x] Fixed in `Source/Core/survival_play.hpp`: once the player was out, E or
  the A button still ran `use_nearby()`, so a hurt player spent a medkit, a
  player teleported back by the door opened it, and "Nothing to use here." or
  "You patch yourself up." replaced "You escaped.". Use is now ignored until
  the level is reset; movement and the stalker already stopped there.
  - Before choosing this, seeded random-input runs (Linux, ASan/UBSan) found
    no failures in: the platformer test level (200 x 3,000 frames), 300 random
    editor stages with lifts (4,000 frames each; player never inside a static
    solid, update never refused), Survival Horror (300 x 5,000 frames; player
    and stalker never inside a wall, stalker never stuck while chasing) and
    fighting walking plus knockback (3,000 rounds; never overlapping, crossing
    or leaving the arena).
  - New `survival_won_input_test` (CMake foreach list and smoke list): use
    before winning still opens the door; after winning, single, held and
    repeated presses keep health, the medkit, the key and the closed door,
    and the win message; reset brings use back. It fails check 7 on the old
    header. It, survival_play, survival_play_edge, survival_stalker_sight,
    survival_wall_contact and survival_bridge_motion passed with g++ C++17
    ASan/UBSan `-UNDEBUG`.
  - [ ] Windows PC: escape in Survival Horror with a medkit while hurt, press
    E / A: the win text stays and nothing is used.

### Platformer: between a death and coming back (Claude, 2026-12-18)
- [x] Fixed in `Source/Core/stage_play.hpp` (plus `CharacterHealth::protect` in
  `stage_character_health.hpp`), found by seeded random play around respawns:
  - A death while the stage faded back in went unseen until the fade ended; the
    player walked, picked things up and opened doors at 0 health meanwhile, and
    a heal pressed then failed the update, so the window restarted the whole
    stage (coins, keys and checkpoints lost). A player who is down now does
    nothing, and a death or fall during the fade-in starts the next fade at
    once, from as dark as the screen already is.
  - Coming back gave no protection, so a checkpoint beside a strong hazard
    killed the player again before the screen was light. Nothing hurts for the
    0.3 s fade-in now; falling still counts.
  - New `stage_play_respawn_test` (CMake foreach list and smoke list): a start
    point inside a deadly hazard with heal pressed throughout (900 frames),
    walking out of it during the fade-in, a start point below the world that
    falls out on every return (screen never back to full light), and 1,500
    frames of random input on 120 generated stages with strong hazards and
    pickups. Fails check 3 on the old header. With g++ C++17 ASan/UBSan
    `-UNDEBUG` and C++20 `-Wall -Wextra -Werror` it passes, as do stage_play,
    stage_play_hazard, _heal, _lift, _pickup, _recovery, _start,
    stage_character_health, stage_checkpoint, stage_transition,
    platformer_abilities and window_self_test.
  - [ ] Windows PC: in the platformer, die on a hazard next to a checkpoint and
    press heal (L / RB) while the screen is dark: the stage fades back in with
    the same coins, and the player is not hit again before it is light.

### Fighting: a second press of attack (Claude, 2026-12-18)
- [x] Fixed in `Source/Core/fighting_command_dispatch.hpp` (with an optional
  out-parameter on `InputBuffer::matches` in `fighting_input_buffer.hpp`): the
  dispatcher latched a command for as long as it still matched anywhere in its
  `max_age` window (20 frames by default), so a second press within 20 frames
  of the first never fired. Tapping attack every six frames for a second gave
  one attack instead of ten, and in the fighting preview a press just after a
  move ended was lost if any press came during the move. A command now fires
  again only for a sequence whose first step began after the last step that
  fired: holding still fires once, each fresh press fires, and a motion
  command needs the whole motion again (not only its last button). Priority
  is unchanged: inputs a higher-priority command used are used up for the
  others. Also split a misleadingly indented line in
  `fighting_move_execution.hpp` (a `-Werror` C++20 build stopped on it).
  - New `fighting_command_repress_test` (CMake foreach list and smoke list):
    taps every six frames, a hold past `max_age` then a new press, a motion
    command repeated within `max_age`, special over jab priority, `clear()`,
    400 seeded random-input rounds (one fire per press run, exactly when the
    hold reaches `min_hold`, for random `max_age`), and a `MatchRuntime` move
    with a tap during it and a tap after it. Fails check 1 on the old headers.
  - Tests run on Linux: the new test with g++ C++17 ASan/UBSan `-UNDEBUG` and
    C++20 `-Wall -Wextra -Wpedantic -Werror`, and through a Linux CMake
    Release build and CTest; fighting_command_dispatch, _input_buffer,
    _gamepad_dispatch, _gamepad, _input_router, _match_runtime,
    _move_execution, _damage, _preview_soak, _stage_runtime,
    _physics_runtime and gameplay_runtime_audio with ASan/UBSan: all pass.
  - Windows CI at b4f51d5: smoke verification (push run 50367650400 and both
    PR runs), fast builds, Qt editor and Blueprint C++20 all green.
  - [ ] Windows PC: in the fighting preview, mash A on a pad: every press
    after the previous attack has ended starts a new attack (before, about
    every other one was eaten); holding A still attacks once.

### Fighting: the finishing blow in a team match (Claude, 2026-12-18)
- [x] Fixed: the fighting preview in `main.cpp` guessed a hit from the
  opponent's health going down. In a Trio or Six match with automatic next
  fighter, the finishing blow brings the next fighter in at full health, so
  health went up, the hit was missed and the knocked-out fighter never slid
  away. `Source/Core/fighting_match_runtime.hpp` now reports each team's
  attack on its latest tick (`MatchRuntime::last_hit(team)`: landed, knocked
  out, damage taken), cleared at the start of each tick, on a refused tick and
  on reset. `main.cpp` slides the fighter when the report says the attack
  landed.
  - New `fighting_hit_report_test` (CMake foreach list and smoke list): solo
    250 hp in hits of 100, 100 and a 50-point finisher; a Trio finishing blow
    reported where the old health guess saw nothing (checked in the test);
    whiffs, one-tick reports, the other team's report, manual next fighter,
    out-of-range teams and reset; the window's knockback sliding the
    knocked-out fighter away; 300 seeded random matches where the reports add
    up to exactly the health the losing team lost, with one KO per fighter.
  - Tests run on Linux: the new test with g++ C++17 ASan/UBSan `-UNDEBUG`, a
    C++20 `-Wall -Wextra -Wpedantic -Werror` syntax check, and a Linux CMake
    Release build and CTest; fighting_match_runtime, _command_repress,
    _preview_soak, _knockback, _stage_runtime, _damage, _roster_health and
    gameplay_runtime_audio with ASan/UBSan: all pass. `main.cpp` passed a
    MinGW g++ C++20 `-Wall -Wextra -fsyntax-only` check.
  - [ ] Windows PC: fighting preview, Trio with automatic next fighter: knock
    out the first opponent; it should slide away on the finishing blow as it
    does on every other hit, and the status line should show F2 at full health.

### Stage camera transitions that do not arrive (Claude, 2026-12-18)
- [x] Fixed in `Source/Core/stage_camera_transition.hpp`: a cancelled stage
  transition snapped the camera to the destination's pose, and a failed load
  left it there, although the player stays in the old stage. Both now put the
  camera back at the pose it started from. Frames while the next stage loads
  were refused (`advance` returned false for a normal wait); a valid step is
  now accepted and changes nothing, a bad one is still refused. The normal
  path (exit, load, enter, finish at the destination) is unchanged.
  - New `stage_camera_transition_cancel_test` (CMake foreach list and smoke
    list): cancel during the exit and during the entry, a failed load after
    the whole exit, 30 frames of loading, bad steps, the normal path, and 400
    seeded random sequences (every pose valid; not arriving returns to the
    start, finishing ends at the destination). Fails check 4 on the old header.
  - Tests run on Linux: the new test and `stage_camera_transition`,
    `stage_transition`, `survival_camera_transition` with g++ C++17
    ASan/UBSan `-UNDEBUG`; C++20 `-Wall -Wextra -Wpedantic -Werror` syntax
    check (with `-Wno-misleading-indentation`, which the older one-line stage
    headers need); Linux CMake Release build and CTest.
  - Windows PC: nothing to see yet; no window uses `StageCameraTransition`
    (the play windows use `StageTransitionSystem` directly). The smoke CI runs
    the test.

### Thrown pickups hit the nearest breakable (Claude, 2026-12-18)
- [x] Fixed in `Source/Core/stage_objects.hpp`
  (`InteractiveStage::resolve_projectile_impacts`, run by
  `PhysicsBridge::advance_stage` every frame): a fast pickup whose move this
  frame crossed two breakable objects hit whichever came first in the stage's
  object list, so a crate thrown past a near box could break the far one and
  leave the near one standing. It now hits the one its path reaches first
  (equal times keep list order). The swept test also counted touching an
  edge as a hit, unlike `Bounds::intersects`: a pickup sliding along the top
  of a box broke it and stopped dead. Touching an edge or corner, or ending
  the frame just touching, is no longer a hit; moving into the box is.
  - New `stage_projectile_order_test` (CMake foreach list and smoke list):
    near box behind a far one in list order (right, left, diagonal), sliding
    on top, grazing a corner, ending a frame touching, a box behind the
    start, a pickup that did not move this frame, two pickups in one frame,
    non-collidable boxes, and 400 seeded random throws checked against
    stepping the move. Fails check 3 on the old header.
  - Tests run on Linux (g++ C++17 ASan/UBSan `-UNDEBUG`): the new test plus
    all 45 `stage_*`, `physics*`, `platformer*`, `fighting_stage*` and
    `survival_play*` tests that build without `<windows.h>`, including
    `stage_character_health` and `stage_objects`; Linux CMake Release build
    and CTest of the new target and `stage_objects`.
  - Windows PC: in the platformer test level, throw a pickup past a near
    crate toward a far one and confirm the near crate takes the hit.

### Platformer play on editor stages, soak (Claude, 2026-12-18)
- [x] Verification for "Gameplay work after 7cf3c28" above, on the project
  stage path rather than the built-in level. New
  `Tests/stage_play_editor_soak_test.cpp` (CMake foreach list and smoke list)
  plays 400 random stages that pass the Play button's own `check_stage`
  (ground, one-way platforms, lifts both ways, timed and constant hazards,
  locked doors with their keys, breakables, one to three start points) for
  3,000 frames each with random move, jump, attack, shield and heal and uneven
  frame times. Every update must succeed (a failure restarts the stage in the
  window), the player stays finite, and while the screen is not dark the
  player is never inside ground, a closed door or an unbroken breakable. It
  also checks two lift cases: a rider carried sideways under a low wall is
  stopped by it and drops off, and a rider lifted towards a ceiling is not
  pushed through it. The run reports how many stages rode a lift (192), died
  (311), broke a breakable (165) and opened a door (154), and fails if any of
  these paths goes unexercised.
  - Result: no new fault found; no source change. Probing outside the editor's
    rules did show a start point placed inside a wall leaves the player inside
    it, but `check_stage` already refuses that before Play (see "Start points
    inside doors and breakables"), so play mode was left as it is.
  - Tests run on Linux: the new test with g++ C++17 ASan/UBSan `-UNDEBUG`
    (7.8 s), a C++20 `-Wall -Wextra -Wpedantic -Werror` syntax check (with
    `-Wno-misleading-indentation`), a Linux CMake Release build and CTest of
    it with `stage_play_start`, `stage_play_lift` and
    `stage_start_point_blocked`; `stage_play`, `_lift`, `_respawn`, `_start`,
    `_hazard`, `stage_start_point_blocked` and `stage_object_editor` with
    ASan/UBSan: all pass.
  - Windows PC: nothing new to check by hand; the smoke CI runs the test.

### Collision rounding: no falling through floors (Claude, 2026-12-19)
- [x] Physics/stage gap, found by a new fuzz test. In
  `Source/Core/stage_physics_bridge.hpp`, `resolve_character_motion` put a
  landing body at `floor_top - height`, which at fractional coordinates can
  round to one step inside the floor. The next step then judged the body as
  already inside the floor and let it fall straight through (reproduced: a
  body landing on ground at y=235.7496 sank 11 px a frame and fell out). Edges
  are now compared with a tolerance of a few rounding steps, a body put against
  the left or top of a block is placed so it never passes that edge, and a
  touch within rounding no longer counts as a hit (before, running flush under
  a ceiling could report `hit_ceiling` while moving sideways). Integer stage
  coordinates behave exactly as before. One-way platforms are unchanged.
  - New `Tests/stage_collision_resolve_fuzz_test.cpp` (CMake foreach list and
    windows-smoke list): 600 random stages of ground, open and closed doors,
    whole and broken crates, hazards and pickups, many snapped to a grid so
    edges touch; about 90,000 moves shorter than the body and smallest block.
    The body must end clear of every solid block, never move further than asked
    or backwards, report wall and ceiling hits only in its direction of travel,
    and an unobstructed move must go exactly where asked. It also replays the
    falling-through case for six frames and walks across three touching tiles.
    The old header fails it (78 failures, including the fall-through case).
  - Tests run on Linux with g++ `-fsanitize=address,undefined -UNDEBUG`: the
    new test plus the 38 other Linux-buildable tests that touch stage physics,
    stage play, survival play or physics characters (stage_physics_bridge,
    stage_physics_basic, stage_ceiling_landing, stage_play*,
    stage_play_editor_soak, survival_bridge_motion, survival_play*,
    platformer_*, fighting_physics_runtime and others): all pass. Five
    hybrid_* and dialogue persistence tests need `windows.h` and are left to
    Windows CI.
  - [ ] Windows PC: in a project stage with a floor at a fractional position
    (drag without Snap), jump and land on it many times; the player never
    sinks into it or drops through.

### One-way platforms at fractional positions (Claude, 2026-12-19)
- [x] Physics/stage gap follow-up: the collision rounding fix above left the
  one-way platform pass unchanged, so it now has its own fuzz. New
  `Tests/stage_one_way_platform_fuzz_test.cpp` (CMake foreach list and
  windows-smoke list) on stopped platforms at scales from 0.01 to 60,000
  units: 4,000 falls must land flush, grounded on that platform, and stay
  exactly there through about 100,000 resting frames under gravity; 4,000
  upward or through-the-surface moves (jumping up through it, already below
  the top and falling or walking, jumping off its top, rising inside the
  landing band) must never be snapped onto it; 1,500 walks across touching
  platforms keep the same height without catching on seams and fall off the
  end; and landing just under a solid block never puts the body inside it.
  No header change was needed: the current `stage_physics_bridge.hpp` passes.
  Mutation check: dropping the "moving down or level" condition, the
  "started above the surface" condition or the held-under-a-block check each
  makes the test fail.
  - Documented behaviour: like solid ground, a frame that asks for no
    vertical move does not report `grounded`; the body is left exactly where
    it is and the next pull of gravity finds the platform again. The
    platformer applies gravity every frame, so this does not show in play.
  - Tests run on Linux with g++ `-fsanitize=address,undefined -UNDEBUG`: the
    new test, stage_collision_resolve_fuzz, stage_physics_bridge,
    stage_ceiling_landing, platformer_physics_character, stage_play,
    stage_play_editor_soak, survival_bridge_motion and fighting_physics_runtime
    all pass; the new test also builds with C++20 `-Wall -Wextra -Werror`.
  - Windows PC: nothing new to check by hand; the smoke CI runs the test.

### Riding lifts at fractional positions (Claude, 2026-12-19)
- [x] Physics/stage gap follow-up to the one-way platform fuzz: lifts. New
  `Tests/stage_lift_ride_fuzz_test.cpp` (CMake foreach list and
  windows-smoke list) plays 1,200 lifts in `StagePlay` with fractional
  positions, sizes and speeds (2 to 1,500 units a second), up, down, sideways
  and slanted, there and back or one way, the player standing still on each
  (even half over its edge): every frame they must be grounded, carried by
  it, feet flush with its top and the same distance from its edge; a one-way
  lift that has stopped keeps them. Then 300 lifts with no floor: walk off,
  fall out of the stage, and the player put back on the lift rides it again
  from the next frame. It found two bugs in `Source/Core/stage_play.hpp`:
  - A start point on a lift: the lift only learned of the player after the
    first frame's collision, so it moved one frame without them. A slow lift
    slid a little under their feet; a fast one going down or sideways left
    them in the air (25 units at 1,500 a second). Same after every respawn.
    New `board_lift()` attaches a player put down flush on a moving lift at
    load and respawn.
  - The stage's size ignored lift paths, so riding a lift below the lowest
    ground (or below 360 in a stage with no ground under it) counted as
    falling out of the stage: the player died, came back on the lift and
    died again. `load` now counts each lift's whole path in the world's
    width and height (the play camera also uses these, so it follows a rider
    there).
  - Mutation check: undoing either fix makes the new test fail.
  - Tests run on Linux with g++ `-fsanitize=address,undefined -UNDEBUG`
    (C++17): the new test and every test including `stage_play.hpp` or
    `stage_physics_bridge.hpp` (20 others: stage_play, stage_play_lift,
    stage_play_start, stage_play_respawn, stage_play_recovery,
    stage_play_editor_soak, stage_play_hazard, stage_play_heal,
    stage_play_pickup, stage_physics_bridge, stage_lift_key_drag,
    stage_object_place, stage_object_checked_edit, stage_start_point_place,
    stage_start_point_blocked, stage_view_drag, platformer_physics_character,
    survival_physics_character, physics_character_cancel,
    physics_provider_exception) pass; the new test also builds with C++20
    `-Wall -Wextra -Werror`.
  - [ ] Windows PC: in a project stage put the start point on a fast lift
    that goes down past the lowest ground and on one that goes sideways;
    press Play and stand still. The player rides both without slipping or
    dying, and the camera follows them down.

### Lifts carrying the player into walls, doors and crates (Claude, 2026-12-19)
- [x] Physics/stage gap follow-up to the lift ride fuzz: what happens when a
  lift carries its rider into something solid it passes under itself. The
  soak test had one such case in whole numbers. New
  `Tests/stage_lift_obstacle_fuzz_test.cpp` (CMake foreach list and
  windows-smoke list) plays 1,500 lifts in `StagePlay` at fractional
  positions, sizes and speeds (5 to 1,500 units a second), sideways, on a
  slant or straight up, into a hanging wall, a locked door or an unbroken
  crate (or, rising, a ceiling below the end of the rise). The player stands
  still, walks with or against the lift, jumps or presses at random, with
  uneven frame times. Every update must succeed, the player stays finite, and
  while the screen is not dark they are never inside the obstacle or the
  ground and never pass from one side of a wall to the other. The run fails
  unless most lifts are ridden and the player is often pressed against the
  obstacle (about 45,000 frames).
  - Result: no new fault found; no source change. Mutation check: taking the
    previous position for collision from after the lift's carry (instead of
    before it) or dropping the held-under-a-ceiling rule in
    `stage_physics_bridge.hpp` each makes the test fail.
  - Tests run on Linux: the new test with g++ C++17
    `-fsanitize=address,undefined -UNDEBUG` (7.6 s) and a C++20
    `-Wall -Wextra -Wpedantic -Werror` syntax check; stage_lift_ride_fuzz,
    stage_play_editor_soak, stage_play_lift, stage_ceiling_landing,
    stage_physics_bridge, stage_collision_resolve_fuzz and
    platformer_physics_character under ASan/UBSan; Linux CMake Release build
    and CTest of the new target; `check_test_registration.py` clean.
  - Windows PC: nothing new to check by hand; the smoke CI runs the test.

### Play camera keeps the player on screen (Claude, 2026-12-19)
- [x] Physics/stage gap follow-up to the lift fuzz tests: the camera that
  follows the player. New `Tests/play_camera_fuzz_test.cpp` (CMake foreach
  list and windows-smoke list) runs 1,200 stages of whole and fractional
  sizes (smaller than the view up to eight screens wide) for 900 frames
  each, about a million frames: walking, turning, jumps and falls, lifts that
  raise the stage's top edge, respawns near and far, standing still, uneven
  frame times and NaN/infinite inputs; plus 200 runs of the screen shake.
  Checks: the camera is finite and inside the current stage every frame, a
  bad input never moves it, the whole player is on screen every frame, a
  still player is settled on, and the shake never grows on its own, stays
  within its amount and dies away.
  - Found and fixed two moments where the player left the screen, in
    `Source/AppShell/play_camera.hpp`: (1) falling onto the stage's bottom
    floor, the eased camera approached its clamped bound ever more slowly
    and the player's feet dropped below the screen for a few frames;
    (2) a respawn just under the 400 px cut distance (for example 378 px)
    was a pan with the player off screen until the camera caught up. The
    eased position is now pushed just far enough to keep the whole player
    in view (`keep_in_view`, before the stage clamp). It only acts at the
    screen's edges, so ordinary easing, the dead zone, cuts and the lead
    are unchanged. The test fails on the old header, and also if the
    per-frame stage clamp is removed.
  - Tests run on Linux: the new test with g++ C++17
    `-fsanitize=address,undefined -UNDEBUG` (0.4 s) and a C++20
    `-Wall -Wextra -Wpedantic -Werror` syntax check; play_camera,
    play_camera_bounds and stage_edit_history_edge under ASan/UBSan; Linux
    CMake Release build and CTest of the three camera targets;
    `check_test_registration.py` clean.
  - [ ] Windows PC: in the platformer, fall from high up onto the lowest
    floor of a tall stage; the player's feet never dip below the window.
    Die and respawn a short way off; the player never vanishes off the edge.

### Survival Horror soak (Claude, 2026-12-19)
- [x] Gameplay after 7cf3c28 follow-up: the Survival Horror level had only
  single-case tests. New `Tests/survival_play_soak_test.cpp` (CMake foreach
  list and windows-smoke list) plays 400 runs of `SurvivalPlay` (about
  326,000 frames): random sticks with NaN and infinite readings, walk, use
  and control swaps, uneven, zero, stalled and bad frame times, and drops at
  random free spots so the key, medkit, cellar door, stalker and exit are all
  reached. Every frame: good updates succeed and bad ones change nothing; the
  player and stalker stay finite, in the house and out of walls and the
  closed door; the stalker stays in the east wing while the door is shut;
  health stays in (0, 100]; a catch counts one death and returns both to
  their posts; the door opens only with the key (spent); items stay taken;
  a won level freezes the player; a frame moves at most a capped 0.1 s; the
  MTBX1 bridge is never refused. The run fails unless it reaches over 50
  keys, 20 doors, 20 heals, 20 deaths, 10 escapes and 100 swaps.
  - Result: no new fault found; no source change. Mutation check: dropping
    the NaN stick guard, the won-level freeze, the closed door from the solid
    list or the 0.1 s frame cap in `survival_play.hpp` each makes it fail.
  - Tests run on Linux: the new test with g++ C++17
    `-fsanitize=address,undefined -UNDEBUG` (5.6 s) and a C++20
    `-Wall -Wextra -Wpedantic -Werror -Wno-misleading-indentation` syntax
    check (the shared stage headers trip that one warning); survival_play,
    survival_play_edge, survival_won_input, survival_stalker_sight and
    survival_wall_contact under ASan/UBSan; Linux CMake Release build and
    CTest of the new target; `check_test_registration.py` clean.
  - Windows PC: nothing new by hand; the smoke CI runs the test. The
    existing Survival Horror hardware line above still stands.

### Fighting command buffer: motions lost to a re-press (Claude, 2026-12-19)
- [x] Gameplay after 7cf3c28 follow-up: the fighting input buffer had only
  hand-picked cases. New `Tests/fighting_input_buffer_fuzz_test.cpp` (CMake
  foreach list and windows-smoke list): 20,000 random commands against
  random histories (gaps in frame numbers, frames near the top of uint64,
  small capacities) compared every frame with a brute-force oracle that
  lists every way the steps fit; 20,000 clean executions (legal holds, empty
  frames up to max_gap, after noise) that must match with the right first
  and last frames and stop matching once aged; 2,000 `CommandDispatch` runs
  (a held button never fires twice, old frames refused).
  - Found and fixed two faults in `Source/Core/fighting_input_buffer.hpp`:
    (1) the matcher took the newest run of each step and never looked
    further, so a motion done inside the window was lost as soon as its last
    button was pressed again (quarter-circle + punch, then mash punch: no
    special, although the first one is still in the buffer). It now tries
    older runs when the older steps do not fit, newest first, with a memo so
    each (step, run) is searched once. (2) `max_gap` is documented as the
    empty frames allowed between steps but allowed one fewer (max_gap 1
    demanded adjacent steps). It now allows max_gap empty frames. The newest
    last step is still preferred, so `CommandDispatch` re-fire rules are
    unchanged (a recovered old motion has an old first frame and does not
    fire twice). The test fails on the old header (11,354 failures) and on
    each fix alone.
  - Tests run on Linux: the new test with g++ C++17
    `-fsanitize=address,undefined -UNDEBUG` (6.5 s) and C++20
    `-Wall -Wextra -Wpedantic -Werror`; every `fighting_*` test plus
    fighting_scene, gameplay_runtime_audio under ASan/UBSan; Linux CMake
    Release build and CTest of the new target and fighting_command_repress;
    `check_test_registration.py` clean.
  - Windows PC: nothing new by hand yet. The fighting preview in `main.cpp`
    only registers a one-button command, so this shows on screen once
    motion commands are added there; the smoke CI runs the test.
- [x] Motion commands in the fighting preview (Claude, 2026-12-19). New
  portable `Source/Core/fighting_preview_moves.hpp`: the jab (A, id 1, 100
  from the caller) plus a quarter-circle special (down, down-forward,
  forward + A; id 2, higher priority, 40 frames, 180 damage), registered for
  both fighters by `add_preview_moves`. Pads go to `MatchRuntime::tick`
  through `facing_relative` (left/right swapped on d-pad and stick when the
  fighter faces left), with `PreviewFacing` keeping the last facing when the
  centres are level or not finite. `Move` gained a trailing `damage` (0 =
  the caller's amount, so existing moves are unchanged) used by
  `MatchRuntime`. `main.cpp` now registers the set and passes facing-relative
  pads (walking still uses the raw pads).
  - New `Tests/fighting_preview_moves_test.cpp` (CMake foreach list and
    windows-smoke list): mirroring, facing, registration, the special on
    both sides with stick and d-pad, the motion away or too slow or with a
    long gap is a jab, held and mashed attack give one special, after a
    cross-up, and a 300-round soak (360 specials) checking every 180 hit
    started with the motion in a model of the fighter's relative input
    history. Fails if mirroring is removed or `MatchRuntime` ignores the
    move's damage. `fighting_preview_soak_test` now sets up the preview the
    same way and feeds d-pad directions too.
  - Tests run on Linux: both with g++ C++17
    `-fsanitize=address,undefined -UNDEBUG`, plus fighting_match_runtime,
    _move_execution, _hit_report, _damage, _command_repress,
    _command_dispatch, _stage_runtime, _gamepad_dispatch,
    _input_buffer_fuzz, _scene and gameplay_runtime_audio; C++20
    `-Wall -Wextra -Wpedantic -Werror` syntax check; Linux CMake Release
    build and CTest of both preview targets; `main.cpp` MinGW g++ C++20
    `-fsyntax-only` (60 warnings before and after, none new);
    `check_test_registration.py` clean.
  - Note: A pressed already on down-forward starts a jab at once, and the
    special cannot cut into a move, so that input stays a jab.
  - [ ] Windows PC: the new Special move line in `HARDWARE_CHECKS.md`
    section 4 (two pads, both sides, after a cross-up).

### Fighting knockback: slides toward the attacker and judder (Claude, 2026-12-19)
- [x] Gameplay after 7cf3c28 follow-up: walking plus hit knockback had only
  hand-picked cases. New `Tests/fighting_knockback_fuzz_test.cpp` (CMake
  foreach list and windows-smoke list): 4,000 rounds of the preview loop
  (`move_fighters`, `FightingKnockback::step`, hits) in arenas of whole and
  fractional widths, fighters of different widths, random and broken pads
  (disconnected, NaN, infinite, out of range), hits from either side at any
  speed and while already sliding, starts against a wall or touching, and
  uneven frame times. Checks every frame: inside the arena, never passing or
  overlapping, no move larger than walk plus slide, an idle fighter never
  moves, a slide only slows and stops in time, the hit sends the fighter
  away from the attacker, y and size unchanged; then rest with no drift.
  - Found and fixed two faults in `Source/Core/fighting_knockback.hpp`:
    (1) `hit()` judged the side from the physics body, which only follows
    the fighter while something slides, so after walking away from the
    round-start spot a hit could send the fighter toward (into) the
    attacker. It now keeps where the host last put each fighter (`at_`,
    updated by `reset` and every `step`). (2) The slide moved through the
    bridge's fixed 1/60 s world step, so at the preview's 100 Hz it moved on
    three frames in five and not at all on the others (judder, and a frame's
    move up to 1.67x speed times frame time). The slide is now set on the
    body for exactly speed times dt and still resolved against the arena
    walls through the bridge. `fighting_knockback_test` gains both cases
    (each fails on the old header); the fuzz test fails on the old header.
  - Tests run on Linux: both knockback tests with g++ C++17
    `-fsanitize=address,undefined -UNDEBUG` (fuzz 4.7 s), plus
    fighting_hit_report, _physics_runtime, _movement, _movement_contact,
    _preview_soak and _match_runtime; C++20 `-Wall -Wextra -Wpedantic
    -Werror` syntax check of the new test; Linux CMake Release build and
    CTest of both knockback targets; `check_test_registration.py` clean.
    `main.cpp` unchanged (same `hit`/`step` calls).
  - [ ] Windows PC: the new knockback line in `HARDWARE_CHECKS.md` section 4
    (walk away from the start, hit from each side, smooth slide).

### Survival Horror inventory: stacks left half full (Claude, 2026-12-19)
- [x] Gameplay after 7cf3c28 follow-up: the inventory had one hand-written
  test. New `Tests/survival_inventory_fuzz_test.cpp` (CMake foreach list and
  windows-smoke list): 20,000 bags of capacity 0 to 9 through random add,
  remove, use_key, count and has_key (ids shared by keys and ordinary items,
  several stack limits per id, zero ids and amounts, amounts over the
  limits), checked against a model of totals: refused calls change nothing,
  add succeeds exactly when the packed result fits, remove takes exactly the
  amount, use_key one key, count saturates, and every kind of item uses
  ceil(total / limit) slots.
  - Found and fixed in `Source/Core/survival_inventory.hpp`: `remove` took
    from the first stacks it found, so medkits 3/3 and 1/3, use one, left
    2/3 and 1/3: two of the six slots for three medkits, and a pickup that
    fits once packed was turned down. It now takes from part-full stacks
    before full ones (smallest first), and ordinary items before a key with
    the same id (before, using items could use up the key). `use_key` takes
    from the smallest key stack. The test fails on the old header (medkit
    case and the packing check at seed 1).
  - Tests run on Linux: the new test with g++ C++17
    `-fsanitize=address,undefined -UNDEBUG` (8.8 s; 0.6 s in Release), C++20
    `-Wall -Wextra -Wpedantic -Werror` syntax check, plus survival_inventory,
    survival_play, _play_edge, _play_soak, _runtime and _controls under
    ASan/UBSan; Linux CMake Release build and CTest of the new target;
    `check_test_registration.py` clean. `survival_play.hpp` unchanged.
  - Windows PC: nothing new by hand (the test level has one medkit stack);
    the smoke CI runs the test.

### Stage runtime save and load: damaged files and tiny lifts (Claude, 2026-12-19)
- [x] Stage editor / physics robustness: the version 7 stage state block
  (`Source/Core/stage_state.hpp`) had one hand-written test. New
  `Tests/stage_state_fuzz_test.cpp` (CMake foreach list and windows-smoke
  list) builds 400 stages only through `InteractiveStage`'s own calls (add,
  configure_*, damage, pickup, release, set_motion, advance_*) with random
  checkpoints, and checks save, load, save is byte-identical; then 3,000
  damaged files (numbers replaced by huge, negative, out-of-range or
  non-numeric values, tokens dropped, files cut short) either are refused
  with the live stage untouched, or load a stage those calls could have made
  and run 300 frames of lifts, doors, hazards and thrown pickups with every
  step accepted and everything finite.
  - Found and fixed:
    - `save_stage_state` left the caller's stream at 17 digits (now put back,
      as `character_model.hpp` already does).
    - `InteractiveStage::replace_all` (`Source/Core/stage_objects.hpp`)
      accepted values no call can produce: a pickup thrown at 1.8e308
      units/s (later steps were refused, so every play frame failed), a lift
      faster than 10,000, a door speed over 10, a locked door with key 0
      (never opens), hazard periods over an hour or with only one period,
      impact damage 0 or over 100,000, and two objects carried by one actor.
      These now refuse the whole stage, so the project keeps its last good
      state. Kept on purpose: a hazard may deal any finite rate
      (`stage_play_hazard_test` check 13 says play caps a hit at full health).
    - `advance_platforms`: a lift whose path is too short to measure at its
      speed (e.g. 5e-320 long, reachable through `configure_platform`) went
      NaN on its first step (speed*dt/length overflowed; fmod(inf,2) is
      NaN). It now stays put, like a zero-length path.
    - The test fails on the old headers (precision check, then the tiny lift
      and the damaged-file limits).
  - Tests run on Linux: the new test with g++ C++17
    `-fsanitize=address,undefined -UNDEBUG` (6 s), C++20 strict syntax check;
    stage_state, stage_objects, stage_checkpoint, stage_projectile_order,
    stage_play, stage_play_lift, _pickup, _hazard, _recovery,
    _editor_soak, stage_lift_ride_fuzz, stage_lift_obstacle_fuzz,
    stage_editor_edit_fuzz and stage_object_editor under ASan/UBSan;
    `check_test_registration.py` clean. `hybrid_project_persistence_test`,
    `dialogue_persistence_test` and `stage_editor_document_test` need
    `windows.h` (via `image_wic.hpp`), so the Windows CI runs those.
  - [ ] Windows PC: save and reopen a project whose stage has a moving lift,
    a locked door and a thrown crate; they should come back as left and Play
    should still start.

### Platformer abilities over time: cooldowns and summons (Claude, 2026-12-19)
- [x] Gameplay robustness in `Source/Core/platformer_abilities.hpp`, which had
  one hand-written test.
  - Found and fixed:
    - Cooldowns and the shield counted down by subtracting each frame's dt,
      and the rounding residue (about 1e-15 s) kept them going one more
      frame at some frame rates: the 4 s shield cooldown took 241 frames at
      60 Hz and 481 at 120 Hz (should be 240 and 480); Heal took 361 at 60 Hz. A timer
      under a microsecond now counts as finished.
    - Summons never left: `summons` only went up, so after 16 casts Summon
      was refused for good, though its spec has a 12 s duration.
      `AbilityState::summon_seconds` now holds each summon's time left
      (oldest first); `advance` removes those whose time is up and frees the
      slot. `configure` refuses a Summon with no lifetime; `advance` refuses
      a state with over 16 summons or a bad summon time, unchanged.
  - New `Tests/platformer_ability_timing_test.cpp` (CMake foreach list and
    windows-smoke list): every ability's cooldown and the shield at 12 frame
    rates (30 to 240 Hz and uneven steps) end on frame ceil(t/dt); 16
    summons, a 17th refused, the oldest leave first, a summon made at 60 Hz
    is gone on frame 720; bad states refused untouched; 200 random runs of
    2,000 frames with random casts and frame times keep every timer in
    range, and a refused cast changes nothing. It fails on the old header.
  - Tests run on Linux: the new test with g++ C++17
    `-fsanitize=address,undefined -UNDEBUG`, C++20 `-Werror -pedantic`
    syntax check; platformer_abilities, gameplay_runtime_audio, stage_play
    and every stage_play_* test, stage_lift_ride_fuzz under ASan/UBSan;
    `check_test_registration.py` clean.
  - Play mode uses only Shield and Heal, so on a Windows PC the change shows
    as the shield and heal cooldowns ending on the same frame at 60 and
    120 Hz.
  - [ ] Windows PC: in the platformer, hold shield (K / LB) against a hazard
    on a 60 Hz and a 120 Hz or higher display; the shield should last 3 s
    and be ready again 4 s after it was raised on both.

### Gameplay timers end on their frame (Claude, 2026-12-19)
- [x] The abilities fix above, applied to the other timers that count down
  by subtracting each frame's dt. The rounding residue kept them one frame
  longer at some frame rates, including platformer play's fixed 60 Hz:
  - Found: respawn protection (0.3 s) lasted 19 frames, not 18; coyote time
    (0.1 s) allowed a jump on a 6th airborne frame, not 5; hazard hit pause
    (0.75 s) ran one frame over at 72, 120, 144 and 240 Hz; finisher active
    time and cooldowns, jump buffer and dash had the same over-run.
  - New `Source/Core/frame_countdown.hpp` (`mtb::gameplay::count_down`,
    `reached`; under a microsecond is done), now used by
    `stage_character_health.hpp` (hit pause, `protect`),
    `platformer_motion.hpp` (coyote, jump buffer, dash),
    `stage_finishers.hpp` (active time, cooldown), `survival_play.hpp`
    (hurt cooldown, message time) and `platformer_abilities.hpp` (same
    rule as before, now shared).
  - New `Tests/gameplay_frame_timer_test.cpp` (CMake foreach list and
    windows-smoke list): 13 frame rates (30 to 240 Hz, 59.94) times 14
    lengths for hit pause, `protect`, finisher active and cooldown; coyote,
    jump buffer and dash at 6 lengths, including a jump on the last coyote
    frame and one frame late; the 60 Hz play values (18, 45 and 5 frames);
    2,000 runs with uneven frame times; bad dt refused untouched. It fails
    on the old headers (checks 7, 8, 10, 12 to 16, 19, 20).
  - Tests run on Linux: the new test with g++ C++17
    `-fsanitize=address,undefined -UNDEBUG`; every test that includes the
    changed headers (platformer, stage_play*, survival_play*, stage
    health/checkpoint/finishers/state, fighting_stage_runtime): 43 passed
    under the same flags; C++20 `-Werror -pedantic` syntax check;
    `check_test_registration.py` clean. `hybrid_project_session`,
    `hybrid_project_persistence` and `hybrid_asset_pipeline` need
    `<windows.h>` and were left to Windows CI.
  - [ ] Windows PC: in the platformer, die on a hazard and confirm the
    respawn fade and protection look unchanged; run off a ledge and jump
    late, which now needs to be within 5 frames (0.1 s) at 60 Hz.

### Stage transitions and effects end on their frame (Claude, 2026-12-19)
- [x] The same residue in the timers that count up. Found: 74 of 204 length
  and frame rate pairs ran one frame over in `StageTransitionSystem` (a 0.5 s
  fade at 30 Hz exited in 16 frames, not 15) and in
  `survival::CameraTransition`, so the transition camera was a hair short of
  its target on the frame loading began; `StageEffects` debris lived one
  frame too long at the same pairs.
  - Fixed with `mtb::gameplay::reached` from `frame_countdown.hpp` in
    `Source/Core/stage_transition.hpp` (elapsed snaps to the length, progress
    exactly 1), `survival_camera_transition.hpp` and `stage_effects.hpp`.
  - New `Tests/stage_transition_timing_test.cpp` (CMake foreach list and
    windows-smoke list): 13 rates times 18 lengths for exit, enter, camera
    move, camera on target when loading starts, and effect life; 2,000 runs
    with uneven frame times counted in exact ticks; bad dt refused untouched;
    a zero-length camera move. Fails on the old headers (checks 2, 5, 8, 11,
    13, 15, 16).
  - Tests run on Linux: the new test with g++ C++17
    `-fsanitize=address,undefined -UNDEBUG`; the 36 tests that include the
    changed headers or their users (stage_play*, survival_play*, finishers,
    checkpoint, camera transition and fighting stage runtime) pass under the
    same flags; C++20 `-Wpedantic -Werror` syntax check;
    `check_test_registration.py` clean.
  - Not changed here: the Survival Horror stalker's 6 s give-up; done in the
    next item.
  - Windows PC: nothing to see by eye beyond one frame; stage transitions are
    not yet wired into a play window. Windows CI runs the new test.

### Survival Horror stalker gives up on its frame (Claude, 2026-12-19)
- [x] The stalker summed each step's dt and gave up once that was `>` 6 s.
  The level steps at a fixed 60 Hz, and 360 steps of 1/60 add up to
  5.999999999999984, so it searched a 361st step (6.017 s) every time.
  - Fixed in `Source/Core/survival_play.hpp` with
    `mtb::gameplay::reached` from `frame_countdown.hpp`: it gives up on
    exactly the 360th step out of sight.
  - New `Tests/survival_stalker_give_up_test.cpp` (CMake foreach list and
    windows-smoke list): gives up on step 360 and not 359; walks to where it
    last saw the player and stays there for 600 more steps; seeing the player
    again 200 steps in starts the 6 s over; through `update()` at 30, 60 and
    120 Hz it gives up on call 180, 360 and 720; at 59.94, 75, 144 Hz and an
    uneven frame time it searches 6 s to the microsecond; NaN and negative
    frame times are refused and leave the search as it was. Fails on the old
    header (check 3).
  - Tests run on Linux: the new test with g++ C++17
    `-fsanitize=address,undefined -UNDEBUG`; the other tests that include
    `survival_play.hpp` or `play_input_map.hpp` (survival_play, _edge,
    _soak, survival_stalker_sight, survival_won_input,
    survival_bridge_motion, play_input_map, play_exit_gesture) pass under
    the same flags; C++20 `-Wpedantic -Werror` syntax check;
    `check_test_registration.py` clean.
  - Windows PC: nothing new to see; the stalker stops searching 1/60 s
    sooner. Windows CI runs the new test.

### Fixed 60 Hz steps from real frame times (Claude, 2026-12-19)
- [x] `StagePlay`, `SurvivalPlay` and `PhysicsBridge::advance` step at a fixed
  1/60 s while the accumulated frame time holds a whole step, compared with a
  strict `>=`. Real frame times are whole clock ticks (ns from steady_clock,
  100 ns from QPC), so a 60 Hz display hands over 0.016666667 or 0.016666666
  s: the accumulator sat a hair under a step and one frame in three ran no
  step while one in three ran two (2,000 of 6,000 each in a simulation), a
  judder on a smooth display. A step is now due within a microsecond
  (`mtb::gameplay::reached`), so the game is never more than 1 us behind the
  clock and a frame 1 ms short of a step still waits.
  - Files: `Source/Core/stage_play.hpp`, `survival_play.hpp`,
    `stage_physics_bridge.hpp`.
  - New `Tests/fixed_step_frame_pacing_test.cpp` (CMake foreach list and
    windows-smoke list): StagePlay and SurvivalPlay fed tick-rounded frame
    times at 30, 50, 59.94, 60, 75, 120, 144 and 240 Hz (1 ns and 100 ns
    ticks) match, frame for frame, a twin given exactly the steps owed; the
    bridge steps its provider exactly as owed at each rate and reports caught
    up; a frame one tick short of 1/60 steps once; 60 frames 1 ms short make
    56 steps, not 60; NaN and negative times still refused. Fails on the old
    headers (checks 6 and 9).
  - Tests run on Linux: the new test with g++ C++17
    `-fsanitize=address,undefined -UNDEBUG`; the 33 tests that include the
    changed headers or their users (stage_play*, survival_*, stage_physics_basic
    and _bridge, platformer_physics_character, the stage object and lift
    edit suites, physics_provider_exception and gameplay_runtime_audio) pass
    under the same flags; C++20 `-Wpedantic` syntax check;
    `check_test_registration.py` clean.
  - Not changed: the fighting preview's 100 Hz loop in `main.cpp` (steps of
    0.01 from ~60 Hz frames are uneven by design).
  - Windows PC: the play windows run on a 15 ms WM_TIMER, so their frame
    times wander more than a microsecond anyway; check by eye that running in
    the test level and Survival Horror looks no worse. Windows CI runs the new
    test.

### SIM MAKE vehicles: a slow road froze the frame (Claude, 2026-12-19)
- [x] `TransportWorld::advance` (used by `SimMakeRuntime::advance_frame`
  through `TransitSystem`) never returned when a road's speed limit or a
  vehicle's top speed was so small that speed x frame time rounded to zero
  (e.g. 8 x the smallest double on a 1/60 s frame): the loop moved nothing
  and spent nothing. Each pass now either uses the rest of the frame or
  finishes the road (snapped to its end), so a frame costs at most one pass
  per road on the route. Ordinary movement is unchanged.
  - Files: `Source/Core/transport_world.hpp`.
  - New `Tests/transport_world_reference_test.cpp` (CMake foreach list and
    windows-smoke list): 120 random cities with one-way and two-way roads;
    `find_route` finds a route exactly when Floyd-Warshall does, every step
    is a road in its direction and the travel time is the fastest one (5,912
    routes); 5,086 vehicles checked at 313,731 moments against a long-double
    model (min of top speed and limit per road); halved frames and 1/240 s
    frames land in the same place; arrival exactly on the last node;
    refused frame times (NaN, +/-inf, negative, over 0.25 s) and zero move
    nothing, mid-route included; a worked 3-4-5 road case; subnormal,
    DBL_MIN and DBL_MAX extremes finish and stay finite. Hangs on the old
    header (CTest timeout), passes in about 6 s under ASan/UBSan.
  - Tests run on Linux: it, `transport_world_test` and
    `transport_transit_test` with g++ C++17 `-fsanitize=address,undefined
    -UNDEBUG`; C++20 `-Wpedantic -Werror` syntax check;
    `check_test_registration.py` clean (268 files, 175 smoke targets).
  - Not changed: a road over about 10^16 m still cannot move a slow vehicle
    (the step is below one unit in the last place); `add_road` accepts such
    values as before.
  - Windows PC: nothing to check by hand; Windows CI runs the new test.
- [x] (2026-12-25) `TransitScheduler` stopped the whole city for good in two
  cases. A line added to a running city with the default first departure (0)
  owed a bus for every gap since the start; once that was more than 16 (the
  batch limit), every later frame was refused, so no vehicle moved again. A
  line with a gap under 1/60 s went over the limit on every 0.25 s frame the
  same way. `add_line` now starts a line whose first departure is already
  past at the current time (as `set_enabled` already did for a line switched
  back on) and refuses gaps under 1/60 s (one bus a frame at 60 Hz; a 0.25 s
  frame then sends at most 16). A refused dispatch still leaves the world
  and timetable unchanged.
  - Files: `Source/Core/transport_transit.hpp` (`add_line`,
    `min_departure_interval`).
  - New `Tests/transport_transit_backlog_test.cpp` (CMake foreach list and
    windows-smoke list): a line added after 100 s sends one bus, not 100, and
    both lines keep their timetable; a future first departure is kept, a past
    one moves to now; 0.001 s, 1/61 s, zero, negative and NaN gaps refused,
    1/60 s accepted with never more than 16 buses a frame over 100 s; one bus
    each 60 Hz frame, 600 in 1,200 frames at 120 Hz; a switched-off line added
    late starts when switched on; through `SimMakeRuntime` a late line keeps
    the city moving. Fails on the old header (16 failed checks).
    `transport_transit_test` and `sim_make_runtime_test` used a 0.001 s line
    to reach the refused-frame rollback; they now check that add_line refuses
    it and reach the rollback with a bus id already on the map.
  - Tests run on Linux with g++ C++20 `-fsanitize=address,undefined -UNDEBUG`:
    the new test, `transport_transit`, `sim_make_runtime`,
    `gameplay_runtime_audio`, `transport_world`, `transport_world_reference`
    and `transport_economy` pass; C++17 `-Wpedantic -Werror` syntax check;
    Linux CMake Release build and CTest of the three transit targets;
    `check_test_registration.py` clean (288 files, 195 smoke targets).
  - [ ] Windows PC: nothing to check by hand (SIM MAKE transit has no editor
    panel yet); Windows CI runs the new smoke target.

### Stage ZIP export: same folder, same archive (Claude, 2026-12-19)
- [x] `write_stage_zip` wrote entries in whatever order the file system
  listed them (hash order on ext4, case-folded on NTFS), so one stage could
  export to differently ordered archives. Entries are now sorted by their
  UTF-8 name bytes (date already fixed at 1980-01-01), so the same stage
  gives byte-identical ZIPs. Also refused now: a size, offset or count equal
  to a ZIP64 marker (0xFFFFFFFF, 0xFFFF entries), and a name a ZIP reader
  could split differently (backslash, `.`/`..` part, leading `/`; only
  possible from a non-Windows file system).
  - Files: `Source/Core/stage_zip.hpp`; `Tests/stage_zip_test.cpp` now uses
    `mtb::utf8_path` (the C++20 `u8path` deprecation warning).
  - New `Tests/stage_zip_reference_test.cpp` (CMake foreach list and
    windows-smoke list): 40 random stage folders (nested folders, empty and
    64 KiB-crossing files, UTF-8 names, empty folders) read back by an
    independent reader from the end record: every central entry matches its
    local header, entries are contiguous, bytes match and CRC-32 matches a
    table CRC (424 files, 13.6 MB); entries in byte order; two exports and a
    folder built in reverse order give identical bytes; an empty folder is a
    22-byte archive; a failed stream, a file instead of a folder, a
    backslash name, a sparse 0xFFFFFFFF-byte file (refused before reading)
    and a symbolic link are refused. Fails on the old header (checks 7, 12).
  - Tests run on Linux: it and `stage_zip_test` with g++ C++17
    `-fsanitize=address,undefined -UNDEBUG`; C++20 `-Wpedantic -Werror`
    syntax check of both; `check_test_registration.py` clean (269 files, 176
    smoke targets).
  - [ ] Windows PC: export a stage as ZIP twice (to two names) and compare
    the files (`fc /b`); they should be identical. Open one in Explorer and
    7-Zip; images with Japanese names keep their names.

### Fighting physics: a half-refused change left body and record apart (Claude, 2026-12-19)
- [x] `FightingPhysicsRuntime::place` and `resolve_after_world_step` each make
  two provider changes (position, then velocity). When the provider took the
  position and refused the velocity, the call returned false with the body
  moved but the runtime's record (bounds, speed) still old, so the next
  resolve swept from the wrong place. Both now put the body back on that
  failure; `place` reads the body first and refuses, changing nothing, when it
  cannot. On false, body and record are as before the call.
  - Files: `Source/Core/fighting_physics_runtime.hpp`.
  - New `Tests/fighting_physics_rollback_test.cpp` (CMake foreach list and
    windows-smoke list): a provider that refuses a chosen change; place and
    resolve with the velocity or the position refused; a refused read; a
    resolve into the arena wall stops flush with speed zeroed; 3,000 random
    hits, places, world steps and resolves with a tenth of changes refused:
    every success leaves record and body agreeing, every refusal changes
    nothing, no fighter ends inside a wall; bad input makes no provider call.
    Fails on the old header (checks 6, 8, 18, 24, 25, 30).
  - Tests run on Linux: the new test and `fighting_physics_runtime`,
    `fighting_knockback`, `fighting_knockback_fuzz` and `fighting_hit_report`
    with g++ C++17 `-fsanitize=address,undefined -UNDEBUG`; C++20
    `-Wpedantic -Werror` syntax check; `check_test_registration.py` clean
    (270 files, 177 smoke targets).
  - Windows PC: nothing to see by hand (BasicPhysics never refuses); Windows
    CI runs the new test.

### Platformer checkpoint respawn: a half-refused respawn moved the body (Claude, 2026-12-24)
- [x] `StageCheckpointSystem::respawn` sets the position, then the speed.
  When the provider took the position and refused the speed, it returned
  false with the body already at the checkpoint, still moving, and the health
  not reset (the same half-applied pattern fixed in fighting physics). It now
  reads the body first (refusing, with no change, if it cannot), and puts the
  old position back when the speed is refused. On false, body and health are
  as before the call.
  - Files: `Source/Core/stage_checkpoint.hpp`.
  - New `Tests/stage_checkpoint_rollback_test.cpp` (CMake foreach list and
    windows-smoke list): no active checkpoint, refused speed, refused
    position, refused read, unknown character, removed active checkpoint,
    then 3,000 random deaths, moves and respawns with a tenth of changes
    refused: every success lands still and healed at the active checkpoint,
    every refusal leaves body and health unchanged. Fails on the old header
    (checks 9 and 31).
  - Tests run on Linux: the new test and `stage_checkpoint`, `stage_play`,
    `stage_play_recovery`, `stage_play_respawn` and `stage_character_health`
    with g++ C++17 `-fsanitize=address,undefined -UNDEBUG`; C++20
    `-Wpedantic -Werror` syntax check; `check_test_registration.py` clean
    (274 files, 181 smoke targets).
  - Windows PC: nothing to see by hand (BasicPhysics never refuses); Windows
    CI runs the new test.

### Fighter roster and animation files: a minus sign loaded a wrong value (Claude, 2026-12-24)
- [x] `load_roster` and `load_animation_config` read numbers with a plain
  `>> unsigned`, which takes "-80" as 4294967216 and "-4294967295" as 1. A
  hand-edited `fighter_roster.cfg` with a frame time of -80 loaded a 50-day
  frame (the fighter froze on its first picture), and a negative column, row,
  facing or animation range could load as a small valid number. Numbers must
  now be plain digits; a sign or other prefix refuses the file and keeps the
  current settings. Paths with a minus sign still load.
  - Files: new `Source/Core/plain_count.hpp`; `fighting_roster_config.hpp`,
    `fighting_animation_config.hpp`.
  - New `Tests/fighting_config_sign_test.cpp` (CMake foreach list and
    windows-smoke list): signed frame time, columns, rows and facings, `+4`,
    hex and overflow refused with settings unchanged; minus signs in paths and
    extra whitespace still load; animation first and count with signs
    refused; 20,000 random edits of a good roster file (a refusal changes
    nothing, a load saves and loads back the same). Fails on the old headers
    (checks 3-7, 22-24, 32).
  - Tests run on Linux: the new test plus `fighting_roster_config_test`,
    `fighting_animation_config_test` and `utf8_text_file_test` with g++ C++17
    `-fsanitize=address,undefined -UNDEBUG`; C++20 `-Wpedantic -Werror` syntax
    check; Linux CMake configure, build and CTest of the new target;
    `check_test_registration.py` clean (275 files, 182 smoke targets).
  - Windows PC: nothing to see by hand (the app only writes the path; the
    numbers come from hand-edited files). Windows CI runs the new test.

### Sound event WAV import wrote over files it did not own (Claude, 2026-12-25)
- [x] `HybridEngine::import_sound_event` opened its destination with
  `trunc`, so a file already at that name was overwritten, and when the
  binding then failed it deleted the file. Two projects saved in one folder
  share `.assets/audio`, and the editor names files by the next asset ID, so
  importing into the second project replaced the first one's `1.wav`. The
  import now refuses a name that is already on disk (a link included) or
  that matches an asset of this project in another letter case or slash,
  before writing anything. The editor tries `<id>.wav`, then `<id>_2.wav` and
  on up to `_100`, and says so if none is free.
  - Files: `Source/Core/hybrid_engine.hpp` (`same_asset_file`, checks in
    `import_sound_event`), `Source/AppShell/main.cpp` (free name).
  - New `Tests/sound_event_import_overwrite_test.cpp` (CMake foreach list with
    the codec source, windows-smoke list): a file of another project is left
    as it was; `.assets/AUDIO/2.WAV`, `.assets\audio\2.wav` and
    `.Assets/Audio/2.wav` are refused when `2.wav` is listed; a failed binding
    removes only the file it wrote. Fails on the old header (check 3).
  - Tests run: MinGW-w64 C++20 builds under Wine 9 of the new test,
    `hybrid_audio_integration_test`, `project_asset_removal_test` and
    `hybrid_engine_test`, all pass; main.cpp MinGW C++20 syntax check clean;
    `check_test_registration.py` clean (280 files, 187 smoke targets). The
    header needs `<windows.h>`, so there is no Linux sanitizer run.
  - [ ] Windows PC: save two projects in one folder, import a WAV for a sound
    event in each, and play both events after reopening each project.

### Switching hazards turn on and off on their frame (Claude, 2026-12-25)
- [x] `advance_hazards` added dt to a hazard's phase each frame and
  `hazard_active` compared it with the on period, so the rounding residue
  (the same one fixed for the other gameplay timers on 2026-12-19) switched
  hazards a frame early or late in 566 of 1,232 period and rate pairs. A
  0.25 s spike at 30 Hz was on 7 frames each cycle instead of 8; at play
  mode's 60 Hz a 0.5 s one stayed on 31 frames the first time, and damage
  followed the wrong frames. Within a microsecond of the on period or the
  cycle's end now counts as reached (`mtb::gameplay::reached`), and the phase
  snaps to 0 at a cycle's end. A phase loaded past one cycle still reads as
  its place in the cycle.
  - Files: `Source/Core/stage_objects.hpp` (`hazard_cycle_phase`,
    `advance_hazards`, `hazard_active`).
  - New `Tests/stage_hazard_cycle_timing_test.cpp` (CMake foreach list and
    windows-smoke list): 11 rates times 112 whole-frame periods over 20
    cycles, state and damage on the exact frame; the two reported cases
    counted per cycle; an hour at 60 Hz with no drift; 500 runs of uneven
    frame times in 1/240 s ticks; loaded phases past a cycle and a hair
    under a boundary; always-on, switched off and refused steps. Fails on the
    old header (1,266 failed checks).
  - Tests run on Linux: the new test and `stage_objects`, `stage_play`,
    `stage_play_hazard`, `_lift`, `_recovery`, `_respawn`, `_start`,
    `_editor_soak`, `stage_state_fuzz`, `stage_character_health`,
    `stage_physics_bridge`, `stage_collision_resolve_fuzz`,
    `stage_editor_edit_fuzz` and `gameplay_frame_timer` with g++ C++17
    `-fsanitize=address,undefined -UNDEBUG`; C++20 `-Wpedantic -Werror`
    syntax check; Linux CMake Release build and CTest of the new target;
    `check_test_registration.py` clean (281 files, 188 smoke targets).
  - [ ] Windows PC: on a stage with a switching hazard, watch a few cycles
    in play mode; it should look the same, a frame steadier at most.

### Doors open and shut on their frame (Claude, 2026-12-25)
- [x] `advance_doors` added speed times dt to a door's progress each frame
  and `door_passable` compared it with 0.95, so the same rounding residue
  as the hazards above left 109 of 1,200 speed and rate pairs a frame late.
  At 24 Hz a door opening at 1 a second was fully open on frame 25 instead
  of 24; at 0.1 a second it let the player through on frame 229 instead of
  228. Shutting doors could stop a hair above 0, which was then saved. A
  door within a microsecond of travel (speed times 1e-6 s) of a mark now
  counts as there, and snaps to exactly open or shut.
  - Files: `Source/Core/stage_objects.hpp` (`door_reached`,
    `advance_doors`, `door_passable`).
  - New `Tests/stage_door_timing_test.cpp` (CMake foreach list and
    windows-smoke list): 14 rates times 100 speeds, passable and fully
    open/shut on the exact frame in both directions; the two reported cases;
    an hour of toggling at 60 Hz; 500 runs of uneven 1/240 s steps; locked,
    disabled and refused steps. Fails on the old header (336 failed checks).
  - Tests run on Linux with g++ C++17 `-fsanitize=address,undefined
    -UNDEBUG`: the new test, `stage_objects`, `stage_play` and its hazard,
    lift, pickup, recovery, respawn, start and editor soak tests,
    `stage_state_fuzz`, `stage_physics_bridge`,
    `stage_collision_resolve_fuzz`, `stage_editor_edit_fuzz`,
    `stage_lift_key_drag`, `stage_lift_obstacle_fuzz`, the object editor,
    place and checked edit tests, both start point tests,
    `stage_hazard_cycle_timing` and `gameplay_frame_timer`, all pass; C++20
    `-Wpedantic -Werror` syntax check; `check_test_registration.py` clean
    (283 files, 190 smoke targets).
  - [ ] Windows PC: in play mode open a keyed door and walk through as it
    opens; it should look the same, a frame sooner at most.

### Lifts reach their ends on their frame (Claude, 2026-12-25)
- [x] `advance_platforms` added speed times dt over the path length to a
  lift's progress each frame, so it carried the same rounding residue as the
  hazards and doors above. A one-way lift sat a hair short of its end for one
  more frame in 252 of 1,600 rate, length and speed pairs (50 px at 40 px/s at
  24 Hz arrived on frame 31, not 30), and a lift going back and forth turned
  and came home a hair short, so it was never exactly at either end. Within a
  microsecond of travel of an end now counts as there and the lift snaps to
  it; at the far end it takes the end point exactly instead of start plus
  path times 1. A lift that covers more than its path in one frame still
  lands exactly on a whole number of legs.
  - Files: `Source/Core/stage_objects.hpp` (`platform_step`,
    `advance_platforms`).
  - New `Tests/stage_platform_timing_test.cpp` (CMake foreach list and
    windows-smoke list): 10 rates times 8 lengths times 20 speeds, one-way
    arrival on the exact frame and three round trips exactly at each end; the
    reported cases; an hour of round trips at 60 Hz; 300 runs of uneven
    1/240 s steps; progress loaded at or a hair under 2, zero-length paths
    and refused steps. Fails on the old header (4,796 failed checks).
  - Tests run on Linux with g++ C++17 `-fsanitize=address,undefined
    -UNDEBUG`: the new test, `stage_objects`, `stage_play` and its lift,
    hazard, pickup, recovery, respawn, start and editor soak tests,
    `stage_state_fuzz`, `stage_physics_bridge`, `stage_lift_key_drag`,
    `stage_lift_ride_fuzz`, `stage_lift_obstacle_fuzz`,
    `stage_editor_edit_fuzz`, `stage_collision_resolve_fuzz`,
    `stage_ceiling_landing`, both transition tests,
    `survival_camera_transition`, `physics_provider_exception`, and the door
    and hazard timing tests, all pass; C++20 `-Wpedantic -Werror` syntax
    check; `check_test_registration.py` clean (284 files, 191 smoke targets).
  - [ ] Windows PC: ride a back-and-forth lift for a few trips in play mode;
    it should look the same, and the rider should not creep off over time.

### Hurt shake and red edge last their quarter second (Claude, 2026-12-25)
- [x] The stage play window's screen shake counted down with a plain
  subtraction, so it carried the same rounding residue as the timers above:
  364 of 900 rate and length pairs ran a frame over, and the 0.25 s hurt
  shake at 60 Hz was on 16 frames, not 15. Restarting (R / Start) or a stage
  recovery also left a running shake and red edge on the fresh start, since
  only the health baseline was cleared there.
  - Files: `Source/AppShell/play_camera.hpp` (`Shake` counts down with
    `mtb::gameplay::count_down`, new `Shake::stop`, new `HurtFeedback` holding
    the shake, red edge and last health), `Source/AppShell/stage_play_window.hpp`
    (uses `HurtFeedback`; restart, recovery and reopen call `reset()`).
  - New `Tests/play_hurt_feedback_test.cpp` (CMake foreach list and
    windows-smoke list): 15 rates times 60 whole-frame lengths end on their
    frame; still and exactly 0 once over; a shake started after five hours of
    frames; a hit flashes 15 frames at 60 Hz; half-point losses, gains and the
    first frame after a reset never flash; reset mid-flash clears both and a
    respawn to full health is not a hit; NaN, negative and infinite frame times
    and NaN health; 500 runs of uneven 1/240 s steps end exactly at 0.25 s.
    The old header ran 364 pairs over (the new test does not compile against
    it, as `HurtFeedback` is new).
  - Tests run on Linux with g++ C++17 `-fsanitize=address,undefined
    -UNDEBUG`: the new test, `play_camera`, `play_camera_bounds`,
    `play_camera_fuzz`, `gameplay_frame_timer` and `stage_edit_history_edge`
    all pass; C++20 `-Wpedantic -Werror` syntax check; Linux CMake Release
    build and CTest of the new target; `check_test_registration.py` clean
    (285 files, 192 smoke targets). `stage_play_window.hpp` is Win32 and was
    not compiled here; Windows CI builds it.
  - [ ] Windows PC: in the platformer take a hit, then press R while the
    screen is still shaking; the restart should start still, with no red edge.

### Sprite animation frames flip on their frame (Claude, 2026-12-25)
- [x] `Playback::step` added delta times speed a frame, so sprite time carried
  the same rounding residue as the gameplay timers above. Frame durations are
  whole milliseconds, and a boundary reached as 99.99999999999999 ms showed the
  old frame one frame longer: 1,737 of 102,456 frame checks over 15 rates and
  18 frame lengths were a frame late, and a one-shot animation such as an
  attack ended a frame late in 33 of 270 pairs. Within a microsecond of a whole
  millisecond now counts as on it, and a loop within a microsecond of its end
  wraps to 0. Other times (0.25 ms steps, seeks to 42.5 ms) are untouched.
  - Files: `Source/Core/sprite_playback.hpp` (`Playback::snap`, `step`).
  - New `Tests/sprite_frame_timing_test.cpp` (CMake foreach list and
    windows-smoke list): every frame of 4 s at each rate and frame length
    matches whole-millisecond time; one-shot ends on its frame; a 100 ms attack
    at 60 Hz completes on frame 6 and returns to idle at 0; ten minutes at
    60 Hz lands back on 0 exactly; half speed; zero and fractional steps; bad
    steps refused. Fails on the old header (4 failed checks).
  - Tests run on Linux with g++ C++17 `-fsanitize=address,undefined
    -UNDEBUG`: the new test, `sprite_playback`, `sprite_animation_binding`,
    `sprite_animation_controller`, `sprite_scene`, and `sprite_character_set`
    (C++20), all pass; C++20 `-Wpedantic -Werror` syntax check;
    `check_test_registration.py` clean (286 files, 193 smoke targets).
  - [ ] Windows PC: in the character preview, play a walk cycle and an attack
    at 60 Hz and 144 Hz; frames should change evenly and the attack should
    hand back to idle without a held last frame.

### Physics world step: a refused step no longer leaves a backlog (Claude, 2026-12-25)
- [x] `PhysicsBridge::advance` kept the time it had not stepped when the
  provider refused (or threw on) a world step. The next frame then ran the whole
  backlog at once: a normal 1/60 s frame ran 15 steps (a quarter-second jump)
  and still reported failure, and with slow 0.25 s frames every later call
  failed for good. Survival's `BridgeMotion` keeps one bridge across level
  restarts, so the stale time also moved the player two steps on the first
  frame after a fallback and restart. A refused step now drops the queued time;
  the 15-step cap (unreachable for dt <= 0.25) drops it too instead of keeping
  a backlog. Normal frames are unchanged.
  - Files: `Source/Core/stage_physics_bridge.hpp` (`advance`).
  - New `Tests/stage_physics_step_failure_test.cpp` (CMake foreach list and
    windows-smoke list): 600 frames at 60 Hz and 1200 at 120 Hz give 600 steps;
    0.25 s frames run 15 steps; slow frames after a refusal succeed again; a
    normal frame after a refusal (at the first, a middle or a thrown step) runs
    one step; refused NaN, negative and over-long times keep the queued half
    step; with `BasicPhysics` a 60 units/s body moves 1 unit, not 15, on the
    frame after a refusal. Fails on the old header (10 failed checks).
  - Tests run on Linux with g++ C++20 `-fsanitize=address,undefined -UNDEBUG`:
    the new test, `stage_physics_bridge`, `stage_physics_basic`,
    `physics_character_cancel`, `platformer_physics_character`,
    `survival_physics_character`, `stage_play`, `stage_play_recovery`,
    `stage_play_lift`, `survival_play`, `survival_play_edge`,
    `survival_runtime`, `stage_checkpoint_rollback` and
    `fighting_physics_runtime` all pass; C++20 `-Wpedantic -Werror` syntax
    check; Linux CMake Release build and CTest of the new target;
    `check_test_registration.py` clean (287 files, 194 smoke targets).
  - [ ] Windows PC: nothing new to try by hand (a refused step needs a faulty
    provider); Windows CI runs the new smoke target.

### Platformer AABB adapter: walls and floors at fractional positions (Claude, 2026-12-25)
- [x] Physics/stage gap. `platformer::advance_with_collision`, the AABB adapter
  the physics provider can replace, still computed a stop as a distance,
  `old + (face - old - extent)`, which can round one step past the face. The
  next frame judged the body as already past that face and ignored the solid:
  on random fractional stages (touching floor tiles ending in a wall) 130 of
  about 2,900 runs dropped through the floor and some walked through the wall.
  The bridge and Survival adapters had this fixed on 2026-12-19; this one was
  missed. Stops are now positions placed at or just short of the face, and
  edges within 1e-7 count as touching, so a body already grazing a face stops
  there. Integer stages and unobstructed moves are exactly as before.
  - Files: `Source/Core/platformer_controller.hpp` (`advance_with_collision`).
  - New `Tests/platformer_controller_rounding_test.cpp` (CMake foreach list and
    windows-smoke list): 3,000 random fractional stages run right for a minute
    (never inside a tile or the wall, never falls, ends flush with the wall,
    stays grounded over tile seams); ten seconds standing on ground at
    y=235.7496; bodies an ulp inside a wall (both sides) or a floor top are
    held or land; a jump into a fractional ceiling; integer flush stops,
    landings and free moves unchanged; one land sound per landing. Fails on
    the old header (6 failed checks).
  - Tests run on Linux with g++ C++17 `-fsanitize=address,undefined -UNDEBUG`:
    the new test, `platformer_controller` and `gameplay_runtime_audio`, all
    pass; C++20 `-Wpedantic -Werror` syntax check; Linux CMake Release build
    and CTest of the new target; `check_test_registration.py` clean (295
    files, 202 smoke targets).
  - [ ] Windows PC: nothing new by hand (play mode uses the physics bridge,
    fixed earlier); Windows CI runs the new smoke target.

### Fighting match soak: whole rounds in every team size (Claude, 2026-12-25)
- [x] Gameplay after 7cf3c28 follow-up: `MatchRuntime` (with `RosterHealth`
  and `TeamElimination` under it) had one hand-written test, one hit per
  round. New soak plays 240 rounds to the end (Solo, Trio and Six, automatic
  and manual tag-in, 40 seeds each) with random punch/kick presses, pads that
  drop out, attack boxes that reach or miss, and teams taking turns going first.
  Each tick it checks: health only drops, by exactly what `last_hit` reports;
  a hit lands only while that team's box reaches, at most once per move (a
  fighter tagging in is not hit by the same move); `knocked_out` exactly at 0;
  the next fighter comes in at full health (automatic) or nobody is active
  until `select_next` picks a living slot, never the fallen one, and a living
  fighter cannot be swapped out (manual); the round ends exactly when a team's
  last fighter falls, with the right winner, and after that ticks and
  `select_next` change nothing; a reset mid-round restores everyone. No bug
  found; the soak catches seven seeded faults (stale `last_hit`, wrong reported
  damage, no once-per-move rule, no `begin_move` on a new move, a victim's
  move left running, manual tag-in left active, wrap-around tag-in order).
  - Files: new `Tests/fighting_match_soak_test.cpp` (CMake foreach list and
    windows-smoke list). No source change.
  - Tests run on Linux with g++ C++17 `-fsanitize=address,undefined -UNDEBUG`:
    the new test, `fighting_match_runtime`, `fighting_damage`,
    `fighting_roster_health`, `fighting_team_elimination` and
    `fighting_hit_report` all pass; C++20 `-Wpedantic -Werror` syntax check;
    Linux CMake Release build and CTest of the new target;
    `check_test_registration.py` clean (296 files, 203 smoke targets).
  - [ ] Windows PC: nothing new by hand; Windows CI runs the new smoke target.
    Open: a blocked hit under 4 damage deals 0 yet counts as landed (sound
    and knockback play); decide whether chip damage should be at least 1.

### Clone Mode workspace recovery (Codex handoff 2026-12-15) • Claude

- [x] Application glue for Codex's scene editor, preview controller, autosave
  and recovery store: `WindowsNext/Source/AppShell/clone_mode_workspace.hpp`
  (portable). On project open `check_recovery()` offers the snapshot only when
  its scene list differs from the project's (same list: no question, viewport
  restored). Accept replaces the list, drops the old undo history and restores
  selection, preview time, scroll and zoom; discard keeps the project list.
  Autosave is held while the offer is unanswered, so opening a project cannot
  overwrite the snapshot being offered. `capture()` always passes
  `VideoSceneWorkspaceState::valid` (NaN zoom, huge scroll, trimmed or deleted
  scene). `project_saved()` retires the snapshot.
- Found: `VideoSceneRecoveryStore::remove_snapshot()` deletes only the primary
  file and `restore()` then returns the `.bak`, so a discarded or saved
  snapshot came back on the next open. The glue works around it by writing the
  current list twice before removing. Codex: please make `remove_snapshot()`
  remove the `.bak` too (the test documents current behaviour and would need
  that one check flipped).
- Test: `clone_mode_workspace_test` (CMake foreach list and
  `windows-smoke.yml`). Passed with g++ C++17 ASan/UBSan `-UNDEBUG`, C++20
  `-Werror`, and a Linux CMake/ctest build. Codex's `video_scene_autosave`,
  `_preview_controller`, `_timeline_editor`, `_timeline_layout` and
  `_persistence` tests also passed here under ASan/UBSan.
- [x] Qt editor Clone Mode panel: a "Video scenes" box under the project
  clone controls (`Source/Editor/workspaces.cpp`). Pick an imported video,
  **Find scenes** reads it with Media Foundation on the thread pool and splits
  it at cuts (Codex's histogram detector, 250 ms samples, at most 600); then
  rename, set video from/to and timeline place (m:ss.mmm), duplicate or
  delete. Every change goes through `EditorDocument::apply`, so the editor's
  own Undo, autosave and recovery cover the scenes (they are already in the
  project file). Finding scenes for one video keeps other videos' scenes and
  merges again on the UI thread in case the list changed during the read.
  The editor now delay-loads mfplat/mfreadwrite (Windows N still starts) and
  checks `media_foundation_available()` first. Qt-free logic in
  `Source/Editor/clone_scene_model.hpp`; test `clone_scene_model_test` (CMake
  and smoke): time text, all-or-nothing edits, IDs, fake-reader scene finding,
  failed reads, the UI-thread merge. Passed under ASan/UBSan (C++17), C++20
  `-Werror` and MinGW; the panel code passed a MinGW + Qt 6 syntax check. The
  editor self-test now adds, edits, refuses a bad edit, copies, deletes and
  undoes a scene in Clone Mode.
- The Qt editor does not use `CloneModeWorkspace` (its document undo and
  autosave already cover scenes); that header stays for a native-window panel.
- [ ] Windows PC: import an MP4 with clear cuts, Find scenes, check the cut
  times against the video, edit a scene, Undo, save, reopen. Not tried with
  a real video yet: CI has no MP4 in the editor self-test.
- [x] Native window Clone Mode panel (Claude, 2026-12-18). A **Video scenes**
  button (id 316, Timeline band beside Import MP4) opens a tool window
  (`AppShell/clone_mode_window.hpp`): the project's scenes in timeline order,
  Name, Video from/to and Timeline at (m:ss.mmm, as in the Qt panel), Apply,
  Duplicate, Delete, Undo, Redo. `main.cpp` makes one `CloneModeWorkspace`
  per project (create, open, autosave recovery, Save As to another folder),
  asks on open when `Recovery/video_scenes.autosave` holds different scenes
  (Yes recovers and marks the project unsaved, No retires the snapshot),
  polls autosave from the 10 ms timer and calls `project_saved` after Save.
  - Logic without Win32 in new `AppShell/clone_scene_panel.hpp`: Apply is all
    or nothing and checked against the Qt panel's `edit_scene` first; the
    editor records rename, trim and move as separate steps, so the panel
    groups them and one Undo/Redo takes back one Apply (or a Duplicate, which
    is copy plus " copy" rename). Near the 24 hour end trim and move go in
    the order whose middle state is valid. Groups the editor's 100-step
    history has dropped are forgotten whole, so Undo never lands half way.
  - New `clone_scene_panel_test` (CMake and smoke list): rows and fields,
    one-step Undo/Redo, every refusal changing nothing, the 24 hour order
    (fails with a fixed order), duplicate/delete, 80 actions past the history
    limit landing only on whole states, 3,000 random edits on 200 lists
    agreeing exactly with `edit_scene`, and autosave then recovery on reopen.
    Passed with g++ C++17 ASan/UBSan `-UNDEBUG` and C++20 `-Werror`, with
    clone_mode_workspace and clone_scene_model. `main.cpp` passed a MinGW
    g++ 13 C++20 `-Wall -Wextra -fsyntax-only` check (no new warnings);
    layout check 205 controls, 0 problems.
  - Window self-test (EditDialogue step, runs in CI): opens Video scenes,
    applies a non-English name and new times, has a backwards range refused,
    undoes in one step, duplicates, undoes the copy, closes.
  - [ ] Windows PC: the Video scenes line in `HARDWARE_CHECKS.md` section 1
    (edit, kill the app, reopen, accept and discard).
  - [x] Find scenes in this window (Claude, 2026-12-18, second run). A Video
    box (the project's imported MP4s) and **Find scenes** above the list; the
    button reads **Cancel** while the video is read. New portable
    `AppShell/clone_scene_find_job.hpp`: the work runs on its own thread with
    a copy of the list (Media Foundation reader from `main.cpp`, same as the
    Qt panel), a 100 ms window timer commits it on the UI thread, only that
    video's scenes are replaced against the list as it is now (edits made
    while reading survive), a result for a project opened meanwhile is
    dropped (`CloneScenePanel::serial()`), Cancel or closing the window stops
    the reader at its next frame, and a refused recovery offer blocks it.
    New `CloneModeWorkspace::replace_scenes` writes the recovery snapshot at
    once and marks the project unsaved.
  - Limitation: Codex's `VideoSceneTimelineEditor` has no undoable
    whole-list step, so Find clears Undo/Redo here (the window asks first
    when there is something to undo). **Codex request:** add
    `bool replace_scenes(VideoSceneList)` to the editor that calls
    `remember()` and bumps the revision; the panel can then make Find one
    Undo step and drop the confirmation.
  - New `clone_scene_find_job_test` (CMake foreach list, links Threads, and
    smoke list): commit and snapshot, edits during the read, cancel, failed
    read / zero length / throwing work, a stale project, an open recovery
    offer, an hour-long job closed promptly and destroyed while running.
    Passed with g++ C++17 and C++20 ASan/UBSan `-UNDEBUG`, TSan (3 runs),
    C++20 `-Werror`, MinGW g++ 13 build, and Linux CMake/ctest with
    clone_scene_panel and clone_mode_workspace. `main.cpp` passed a MinGW
    g++ 13 C++20 `-fsyntax-only` check with no new warnings.
  - Window self-test (CheckTimelineVideo step, runs in CI): opens Video
    scenes, finds scenes in the imported fixture MP4 through the real button
    and worker thread, checks they arrive, then restores the list and
    retires the snapshot.
    Passed on Windows CI at 2e0c311 (fast build window self-test: "2 scenes
    found in 4 frames" from the red/green fixture; smoke 143 tests including
    `clone_scene_find_job_test`; Qt editor and Blueprint C++20 green).
  - [ ] Windows PC: Video scenes, choose an imported MP4 with clear cuts,
    Find scenes; compare the cuts with the video; try Cancel on a long video
    and closing the window mid-read.
  - [x] Preview of the selected scene in this window (Claude, 2026-12-18,
    third run). Under the status line: the scene's picture (letterboxed),
    a slider over the scene and "m:ss.mmm in the video, m:ss.mmm into the
    scene". The slider's ends are the scene's first frame and its last
    millisecond, so it never shows the next scene; choosing a scene starts
    at its first frame, a trim pulls the position inside. New portable
    `AppShell/clone_scene_preview.hpp`: frames are decoded on their own
    thread, latest request wins (a drag decodes the frame in hand and the
    newest, no backlog), the frame already asked for is not decoded again,
    and a finished frame is shown only if it still matches the project,
    scene, video and range selected now. The video file is resolved on the
    UI thread; `main.cpp`'s decoder (COM + Media Foundation started on the
    preview thread) keeps one `WindowsVideoReader` open per video and seeks
    only to go back or jump over 2 s. Closing the window ends the thread
    and closes the reader.
  - New `clone_scene_preview_test` (CMake foreach list, links Threads, and
    smoke list): slider stops and round trip, 3 ms, 1 ms and 24 hour-end
    scenes, the label, latest-wins while the decoder is held, no repeat
    decode, a new file for the same frame, unreadable / throwing / wrong-size
    frames, no Media Foundation, decoder made and destroyed on the worker,
    close mid-frame, stale frames after reselect, trim and delete. Passed
    with g++ C++17 ASan/UBSan `-UNDEBUG`, C++20 `-Werror` TSan (3 runs) and
    a Linux CMake Release ctest with the other clone tests. `main.cpp`
    passed a MinGW g++ 13 C++20 `-fsyntax-only` check (61 warnings before
    and after, none new).
  - Window self-test (CheckTimelineVideo step): after Find scenes, picks
    the first found scene and expects a decoded fixture frame, then again
    after the slider's End and Home (4 s each).
  - First CI pass at fc3185a: two of three fast builds passed ("scene
    preview: frames shown"); one window self-test ran past its 60 s limit
    without a log. Cause not found (no Windows here); the preview's waits
    were up to 3 x 15 s, and closing the window joined the preview thread
    with no limit. Fixed so a stuck Media Foundation read can no longer
    freeze the window or the self-test: `stop()` waits at most 2 s, then
    leaves that worker to finish alone on its own shared state (late frame
    dropped, decoder still closed on its thread) and the next request
    starts a new worker; self-test waits cut to 4 s and a failure is noted
    in the log. New `stuck_reader` case in `clone_scene_preview_test`
    (ASan/UBSan C++17, TSan C++20 x5; MinGW static build). If the self-test
    log shows "scene preview: no frame", the reader stalled on the runner.
    Passed on Windows CI at 5df0cbb: all three fast builds logged "scene
    preview: frames shown" after "2 scenes found in 4 frames"; smoke,
    Qt editor and Blueprint C++20 green (smoke builds and runs
    `clone_scene_preview_test`).
  - [ ] Windows PC: Video scenes, choose a scene, drag the slider through
    it; the picture follows without lagging behind and never shows the
    next scene; pick another scene while dragging; close the window
    mid-drag.

## Blueprint Studio — approved direction and development tasks

Approved product decisions are recorded in [WindowsNext/docs/BLUEPRINT_STUDIO_SPEC.md](WindowsNext/docs/BLUEPRINT_STUDIO_SPEC.md):
- [x] Both interpreted graphs and native C++-compiled graphs. (compiled graphs: PR of `claude-blueprint/native-graphs`, asked for per project)
- [ ] One shared Blueprint system for all studios plus shared Core.
- [ ] AI assistance is optional; graph authoring and execution work without AI.
- [ ] Visual node editing plus editable C++ integration.

### Codex — shared Core and focused tests
- [ ] Audit existing graph/scripting/event/persistence interfaces before adding abstractions.
- [x] Define versioned graph, typed node/pin/connection contracts.
- [ ] Implement graph validation, diagnostics and deterministic interpreted execution.
- [ ] Add cancellation/resource limits, graph persistence, migration and recovery.
- [ ] Define typed C++ service/node bridge contracts and focused regression tests.
- [x] Add interpreter/compiler parity tests when the native compiler is integrated. (`native_blueprint_parity_test`)

### Claude — GUI, compiler and Windows integration
- [ ] Implement Blueprint Studio canvas, node palette, properties, tabs and resizable panels.
- [ ] Add graph editing, copy/paste, undo/redo, search and debug UI.
  Undo/redo, copy/paste, node search, multi-node selection and a pin Watch
  panel done (Claude, 2026-12-25); further debug UI (variables, call stack)
  still open.
  New `Source/Core/blueprint_edit_history.hpp` (Qt-free): the editor records
  the whole graph plus node positions and Integer values before each edit.
  A click that moves nothing or a dialog left unchanged adds no step, and a
  drag is one step. Undo in the middle of a drag drops that drag. If a step
  cannot be shown, both stacks stay as they were. The history keeps 100
  steps and is cleared when another graph opens. Blueprint Studio
  (`Source/Editor/blueprint_studio.cpp/.hpp`) gets Undo and Redo buttons and
  the standard keys (Ctrl+Z; Ctrl+Y or Ctrl+Shift+Z). These cover adding,
  deleting and moving nodes, wiring, disconnecting and setting values.
  Breakpoints are not undo steps; an undo that removes a node drops its
  breakpoint. The editor self-test now undoes and redoes a wire, then
  deletes the Add node and undoes that (nodes, three wires and values come
  back). Its log line gains "undo/redo".
  - Tests run on Linux: new `blueprint_edit_history_test` (11 groups: walk
    back and forward, redo branch dropped, no-op edits, drag coalescing,
    commit without begin, undo mid-drag, refused apply, aliasing, limit,
    `same_graph` fields, clear) with g++ C++20 and C++17, -Wconversion
    -Wshadow -Werror, ASan/UBSan, -UNDEBUG; it and `blueprint_profiler_heat_test`
    through CMake Release and CTest. Registered in the CMake Blueprint
    foreach, the smoke list and `blueprint-cxx20.yml`.
  - The workspace self-test ran on Linux under Qt 6.4 offscreen with ASan and
    UBSan, using a stub document and Workspace base. All items passed,
    including undo/redo. The first push (e8136264) failed the Windows Qt
    editor self-test because Redo stayed disabled after an Undo: the buttons
    were refreshed before the step moved stacks. Fixed in the next commit.
  - [ ] Windows PC, Blueprint Studio: add three nodes, wire them, drag one,
    set an Integer value, delete a node. Press Ctrl+Z repeatedly: each
    edit comes back in reverse order, and a drag comes back as one step.
    Then press Ctrl+Y to redo them. Make an edit after an undo; Redo should
    be disabled. Switch graphs: Undo should be disabled.
  Copy and paste (Claude, 2026-12-25): new `Source/Core/blueprint_clipboard.hpp`
  (Qt-free). `copy_fragment` takes chosen nodes and only the wires between
  them; `paste_fragment` adds them under fresh ids above the graph's highest
  (never into a gap) and returns old -> new ids. A paste is whole or nothing:
  refused with the graph untouched for an empty or damaged fragment
  (duplicate or zero ids, wires to missing nodes or pins, wrong-way or
  mismatched wires), node or wire limits, or no ids left. Blueprint Studio:
  Ctrl+C copies the selected node, Ctrl+V pastes 32 units along (further each
  time), Ctrl+D duplicates without touching the clipboard; the node menu has
  Copy and Duplicate and the empty canvas has Paste here. Integer values come
  along, breakpoints do not; the clipboard stays across graphs of the project
  (not the system clipboard). Each paste is one undo step and a refused paste
  adds none. The editor self-test copies and pastes the Integer 2 twice,
  duplicates Add, pastes again and undoes all four; its log gains "copy/paste".
  - Tests run on Linux: new `blueprint_clipboard_test` (inner wires only,
    fresh ids, pin ids kept, paste into an empty or gappy graph, ten refusal
    cases with the graph unchanged, last free id, an older invalid graph not
    made worse, paste as one undo step, 300 random copy/paste rounds stay
    valid) with g++ C++17 and C++20, -Wconversion -Wshadow -Werror,
    ASan/UBSan, -UNDEBUG; it and `blueprint_edit_history_test` through CMake
    Release and CTest. Registered in the CMake Blueprint foreach, the smoke
    list and `blueprint-cxx20.yml`; `check_test_registration.py` clean (290
    files, 197 smoke targets). The workspace self-test ran on Linux under Qt
    6.4 offscreen with ASan/UBSan (stub document and Workspace base): all
    items ok, including copy/paste.
  - [ ] Windows PC, Blueprint Studio: select an Integer node with a value,
    press Ctrl+C then Ctrl+V twice: two copies with the value appear down and
    to the right. Ctrl+D on a wired node gives an unwired copy. Right-click
    empty canvas, Paste here: the copy lands under the mouse. Ctrl+Z removes
    each paste in turn. Copy in one graph, switch graph, paste.
  Find a node (Claude, 2026-12-25): new `Source/Core/blueprint_node_search.hpp`
  (Qt-free). Every word typed must match the node's name, category, whole
  value ("2" finds the Integer 2, not 12) or id ("7" or "#7"); A-Z ignore
  case, other UTF-8 text matches as typed. Hits rank whole name, name start,
  word start, inside the name, then category/value/id only; ties go to the
  lower id. `next_match` steps on or back and wraps. Blueprint Studio gets a
  "Find node (Ctrl+F)" box next to Undo/Redo: typing selects the best match
  and pans it to the middle (zoom kept), Enter or F3 goes to the next match,
  Shift+F3 to the previous, Esc clears and returns to the graph, and a count
  ("2 of 5", "No match") follows edits and graph switches. A translated
  palette name and the English one both find a node. Searching is not an
  edit (no undo step). The editor self-test finds "integer" (first, Enter to
  the second, wrap, Shift back), a value, a #id, a miss that keeps the
  selection, and "math add"; its log gains "find".
  - Tests run on Linux: new `blueprint_node_search_test` (10 groups: empty
    queries, case and id order, rank order, all words must match, whole
    values incl. int64 limits, ids incl. "#07" and the largest id, id 0 and
    duplicates, UTF-8, stepping and wrap, 300 random graphs checking order,
    uniqueness and entry-order independence) with g++ C++17 and C++20,
    -Wpedantic -Wconversion -Wshadow -Werror, ASan/UBSan, -UNDEBUG, and
    through CMake Release and CTest. It fails on two broken copies (value
    matched as a substring; name start ranked as inside). Registered in the
    CMake Blueprint foreach, the smoke list and `blueprint-cxx20.yml`;
    `check_test_registration.py` clean (291 files, 198 smoke targets). The
    workspace self-test ran on Linux under Qt 6.4 offscreen with ASan/UBSan
    (stub document and Workspace base): all items ok, including find.
  - [ ] Windows PC, Blueprint Studio: with a few nodes (two Integers), press
    Ctrl+F, type "int": the first Integer is selected and centred, the box
    shows "1 of 2". Enter, F3 and Shift+F3 move between them; type a value
    or "#3"; type nonsense ("No match", selection stays); Esc returns to the
    canvas so Delete removes the node again.
  Multi-node selection (Claude, 2026-12-25): new
  `Source/Core/blueprint_selection.hpp` (Qt-free). `NodeSelection` keeps the
  chosen ids sorted with a primary node (the one Find and menus use). Click
  picks one node; Ctrl+click adds or removes; a click on empty canvas clears
  (Ctrl keeps); pressing a chosen node keeps the group so it can be dragged,
  and a click there without moving leaves that node alone. Shift+drag on empty
  canvas draws a box (touching counts) that replaces the selection, Ctrl+Shift
  adds; Ctrl+A chooses all, Esc clears. A drag moves every chosen node as one
  undo step; Delete removes them all with their wires as one step
  (`remove_nodes`); Copy, Ctrl+D and the node menu take the whole group with
  the wires between them; a paste selects all pasted nodes. Right-click inside
  a group keeps it ("Delete N nodes"). Plain drag on empty canvas still pans.
  The editor self-test drives the real mouse and keys: box over the two
  Integers, Ctrl+click Add, drag the three (one undo), copy/paste the group
  (two inner wires), delete it (one undo/redo), Ctrl+A, a click inside the
  group, Esc. Its log gains "multi-select".
  - Tests run on Linux: new `blueprint_selection_test` (basics, choose and
    select all, prune, mouse press/release rules, boxes incl. edges and
    non-finite corners, removal, group copy, 300 random rounds checking the
    invariants) with g++ C++17 and C++20, -Wpedantic -Wconversion -Wshadow
    -Werror, ASan/UBSan, -UNDEBUG, and through CMake Release and CTest. It
    fails on two broken copies (no collapse on click; box edges exclusive).
    Registered in the CMake Blueprint foreach, the smoke list and
    `blueprint-cxx20.yml`; `check_test_registration.py` clean (292 files, 199
    smoke targets). The workspace self-test ran under Qt 6.4 offscreen with
    ASan/UBSan (stub document and Workspace base): all items ok, including
    multi-select; it reports FAILED when box selection is disabled.
  - [ ] Windows PC, Blueprint Studio: Shift+drag a box over two nodes, then
    Ctrl+click a third: three outlines, the last brighter. Drag one: all three
    move; Ctrl+Z puts them back in one step. Ctrl+C, Ctrl+V: the copies keep
    their wires to each other. Delete removes all three; Ctrl+Z brings them
    back with wires. Ctrl+A then Esc. A plain drag on empty canvas still pans.
  Watch panel (Claude, 2026-12-25), the first debug view past
  breakpoints/step/trace: new `Source/Core/blueprint_pin_watch.hpp`
  (Qt-free). `PinWatchList` keeps up to 64 watched data outputs sorted by
  node and pin (no ids of 0, no duplicates, execution pins and inputs never
  kept by `prune`); watching a node is all its data outputs or nothing.
  `refresh` reads each pin and flags a change (the first value counts; a pin
  with no value keeps the last one shown); a new run forgets values.
  `format_watch_value` gives short, valid UTF-8 text (floats to 6 digits,
  NaN/inf, quoted strings cut with "...", control characters as spaces,
  damaged bytes as '?'). The executor (`blueprint_executor.hpp`) gains
  `last_value(graph, node, pin)`: the last value an output was given,
  including data-only nodes (kept from their last evaluation, which
  `output()` never showed); stop keeps it, unload drops it. Blueprint Studio:
  right-click a node, "Watch outputs" (or "Stop watching outputs"); a cyan
  diamond marks it on the canvas. A new Watch tab lists Node, Pin, Value and
  Changes, bold when the value changed since the last update, refreshed on
  every tick, pause and step; double-click a row to find the node; Remove and
  Clear. Watches follow undo and delete (pins that leave the graph go) and are
  cleared when another graph opens. Not an undo step. The editor self-test
  watches Add and the Integer 2 after a run (5 and 2), checks Add shows "not
  run yet" while held before Print and 5 after Step node, stops watching Add
  and clears; its log gains "watch".
  - Tests run on Linux: new `blueprint_pin_watch_test` (8 groups: basics and
    limit, node outputs and toggle incl. all-or-nothing at the limit, prune,
    refresh and change flags, formatting incl. UTF-8 cuts at every limit 0-39,
    executor last_value over three runs, stop and unload, a faulted run, 300
    random rounds) with g++ C++20, -Wpedantic -Wconversion -Wshadow -Werror,
    ASan/UBSan, -UNDEBUG, and under TSan; it fails when pure values are not
    kept. `blueprint_executor_test` (also TSan), `blueprint_executor_errors_test`,
    `blueprint_clipboard_test` and `blueprint_edit_history_test` still pass;
    pin watch and executor tests through CMake Release and CTest. Registered
    in the CMake Blueprint foreach, the smoke list and `blueprint-cxx20.yml`;
    `check_test_registration.py` clean (293 files, 200 smoke targets). The
    workspace self-test ran under Qt 6.4 offscreen with ASan/UBSan (stub
    document and Workspace base): all items ok, including watch.
  - [ ] Windows PC, Blueprint Studio: build On Start -> Print(Add(Integer 2,
    Integer 3)). Right-click Add, Watch outputs: a cyan diamond appears and
    the Watch tab shows "not run yet". Run: the row shows 5 in bold. Put a
    breakpoint on Print and run again: Add shows "not run yet" until Step
    node, then 5. Right-click Add, Stop watching outputs; delete a watched
    node and Ctrl+Z (its row goes and does not come back by itself).
  Large graphs open in seconds (Claude, 2026-12-25): `validate_graph` (run on
  every load and save) found both ends of each connection by scanning all
  nodes, then all pins of the node, and a repeated connection rescanned the
  earlier ones. A graph inside the loader's own limits (100,000 nodes,
  500,000 connections, 4,096 pins a node) could take many minutes: a 6 MB
  file of 250,000 links between two wide nodes plus 250,000 copies of the
  last took 68 s at -O2 before it was refused. Connection ends now go through
  a node-id index and a per-node sorted pin index (first node and first pin
  with an id win, as the scan did), and repeats through an exact-match set.
  Diagnostics, their order and their contents are unchanged. Now 0.7 s for
  that file and 1.3 s for a full-size graph under ASan.
  - Files: `Source/Core/blueprint_graph_document.hpp`; new
    `Tests/blueprint_graph_validation_scale_test.cpp` (CMake Blueprint
    foreach, smoke list, `blueprint-cxx20.yml` with sanitizers): 20,000 random
    small graphs give exactly the old validator's diagnostics with default and
    tight limits; the 500,000-connection file is refused under 10 s with the
    open graph kept; a 100,000-node graph with 500,000 connections and a
    4,096-pin node validates under 10 s, saves (13 MB) and loads back. It
    fails on the old header (68 s).
  - Tests run on Linux: the new test, `blueprint_graph_document`,
    `blueprint_graph_serialization`, `blueprint_clipboard`,
    `blueprint_selection`, `blueprint_executor` and
    `blueprint_executor_errors` with g++ C++17/C++20 ASan/UBSan `-UNDEBUG`;
    C++20 `-Wpedantic -Wconversion -Werror`; `check_test_registration.py`
    clean (297 files, 204 smoke targets).
  - [ ] Windows PC, Blueprint Studio: open a large saved graph (thousands of
    nodes); it opens without the window stopping responding.
- [x] Own CMake/toolchain and native C++ graph compilation integration.
- [ ] Connect compile/run/debug controls and studio-specific node libraries.
- [ ] Integrate optional AI assistance with preview/approval and local-first provider routing.
- [ ] Verify Windows GUI, native compilation, runtime and packaging.

### Joint acceptance gates
- [x] Verify interpreted/compiled parity for supported nodes. (206 graphs, Windows and Linux)
- [ ] Verify graph save/reopen, recovery and schema migration.
- [ ] Verify all studio node libraries use shared Core interfaces.
- [ ] Verify AI can be disabled completely.
- [ ] Run focused tests, full regression, Windows x64 build and manual GUI checks.
- [ ] Record commits and test evidence before marking tasks complete.


## Blueprint debugger and profiler — Core implementation added

- [x] Add bounded debugger event history, graph/node breakpoints, run/pause/step/stop state and execution hooks in `blueprint_debugger.hpp`.
- [x] Add thread-safe per-node timing, calls/failures, min/max/mean/EMA, slow-node summaries and CSV export in `blueprint_profiler.hpp`.
- [x] Add focused regression source and register `blueprint_debugger_profiler_test` in the full CTest suite.
- [x] Claude: connect pre-dispatch breakpoint gate and node lifecycle hooks to the real Blueprint executor.
  Done earlier in `Source/Core/blueprint_executor.hpp` (breakpoint checked before
  each dispatch, every node in a `NodeScope`, `graph_tick_finished` per tick);
  covered by `blueprint_executor_test` groups 4, 5, 9, 12 and 13. Ticked on
  2026-12-18 after checking the code.
- [x] Claude: wire Run/Pause/Step Node/Step Graph/Stop, trace history and breakpoint UI.
  Done earlier in `Source/Editor/blueprint_studio.cpp` (Run, Pause, Resume,
  Step node, Step graph, Stop; right-click breakpoints; trace and profiler
  tabs). Windows GUI check is the Breakpoints item below.
- [x] Claude: run project Blueprints in native play and the editor play test; include them in export, duplicate and clone ([BLUEPRINT_RUNTIME.md](WindowsNext/docs/BLUEPRINT_RUNTIME.md)).
- [x] Claude: connect profiler snapshots to the node heat map/performance panel and CSV export action.
  Claude (2026-12-18): new `Source/Core/blueprint_profiler_heat.hpp` turns a
  profiler snapshot into a 0..1 heat per node (share of the slowest node's total
  time; NaN, infinite or negative timings count as 0, an all-zero graph has no hot
  node, failing nodes are flagged) and a blue -> amber -> red colour ramp. Blueprint
  Studio's Profiler tab gains a "Heat map" switch (a coloured bar under each node on
  the canvas) and "Export CSV…" (Core `export_csv` for the open graph, written with
  QSaveFile). The editor self-test now also checks the heat map (on and off) and the
  exported CSV. New `blueprint_profiler_heat_test` (CMake foreach, smoke list and
  blueprint-cxx20.yml).
  - Tests run on Linux: `blueprint_profiler_heat_test` with g++ C++20, -Wconversion
    -Werror, ASan/UBSan; it and `blueprint_debugger_profiler_test` through CMake and
    CTest. `blueprint_studio.cpp` syntax-checked against Qt 6.4 headers with a stub
    document (the real editor build is Windows-only).
  - [ ] Windows PC, Blueprint Studio: run a graph, open Profiler; the slowest node
    has a full red bar, others shorter and bluer; untick Heat map and the bars go.
    Export CSV… saves a file that opens in Excel with one row per node.
- [x] Build and run the focused test on the repository's supported toolchains; Done with MSVC and g++. Windows GUI validation remains required.

Implementation and API contract: [BLUEPRINT_DEBUGGER_PROFILER_HANDOFF.md](WindowsNext/docs/BLUEPRINT_DEBUGGER_PROFILER_HANDOFF.md). These are Core helpers only; graph execution, variable inspection, GUI integration and runtime parity are not yet complete.

### Failure blame and breakpoints on data-only nodes (Claude, 2026-12-18)
- [x] Fixed in `Source/Core/blueprint_executor.hpp`: a failing pure node wrote
  the graph's error straight away. If the node reading it caught the failure
  and carried on, the error stayed: `error()` reported a fault on a healthy,
  idle graph, and a later real failure was blamed on the old pure node (the
  wrong node marked red on the canvas). The innermost failure now travels up
  with the exception and `error()` is written only when the graph faults.
- [x] Breakpoints on data-only (pure) nodes were offered on the canvas but can
  never be hit (they run inside their reader). New `can_hold_breakpoint()` in
  the executor header; Blueprint Studio greys out "Add breakpoint" on those
  nodes (removing an old one still works) and drops such breakpoints when a
  saved layout is opened.
  - New `blueprint_executor_errors_test` (CMake foreach list, smoke list and
    `blueprint-cxx20.yml`): a coping reader leaves no error, a later failure
    names the right node, a three-deep pure chain still names the innermost
    node, a reader failing for its own reason after coping, which nodes can
    hold a breakpoint, and that the executor never holds on a pure one. It
    fails on the old executor ("error(1).node == 0" at group 1).
  - Tests run on Linux: the new test with g++ C++20 `-Wpedantic -Wconversion
    -Werror` ASan/UBSan `-UNDEBUG`; `blueprint_executor_test` and
    `blueprint_execution_hooks_test` with ASan/UBSan, the executor test under
    TSan, `blueprint_profiler_heat_test`; both executor tests through a Linux
    CMake Release build and CTest. `blueprint_studio.cpp` syntax-checked
    against Qt 6.4 headers with a stub document (the editor build is
    Windows-only).
    Passed on Windows CI at 9a073c8: smoke ran `blueprint_executor_errors_test`;
    fast builds, Qt editor (with Blueprint Studio) and Blueprint C++20 green.
  - [ ] Windows PC, Blueprint Studio: right-click a data-only node (Integer,
    Add); "Add breakpoint" is greyed out. On a Print node it works.

### Breakpoints after Stop, reload and Step (Claude, 2026-12-17)
- [x] Took Codex's four commits from PR 17: run mode per graph in
  `blueprint_debugger.hpp`, and profiler tests that do not depend on timer speed.
  The three Blueprint tests switched off in CMake run again.
- [x] Fixed in `Source/Core/blueprint_executor.hpp`: after Stop, a fault or a
  reload, the next breakpoint held the graph but was missing from the trace; and
  after stepping on to a node with a breakpoint, the next Step ran nothing.
  Both reproduced first in `blueprint_executor_test` (groups 12 and 13).
  - Tests run on Linux (g++ C++20, strict warnings, ASan/UBSan and TSan): all six
    Blueprint suites pass, also through CMake and CTest.
  - [ ] Windows PC, Blueprint Studio: set a breakpoint, Run, Stop, Run; the trace
    lists "breakpoint" both times. Step on to a node with a breakpoint, then Step
    again; that node runs.
- [x] Merged `codex/windows-integrated` (ac29402, 138 commits) and settled the
  project file format as version 9; see [WORK_SPLIT.md](WindowsNext/docs/WORK_SPLIT.md).
  - Registered Codex's 18 waiting voice, dialogue and video scene tests in CMake
    and the smoke list.
  - Build fixes: Codex's PR 66 for the ambiguous `VoiceLinePlayer::bind` call, and
    missing `character::` names in `dialogue_voice_generation_workflow`.
  - Test fixes: `voice_line_player_test` now expects 0.25 (0.5 sample at 0.5 bus
    volume), and `video_scene_timeline_editor_test` expects the three earlier
    edits to stay in the undo history.
  - Tests run: the new suites on Linux with ASan/UBSan; the smoke suite built
    with MinGW and run under Wine, including `hybrid_project_persistence_test`
    with both kinds of version 8 file.
  - [ ] Windows PC: open a project saved by an older build, save it, close and
    reopen it; dialogue lines and scenes are still there.
- [x] Two regressions from the merge, found by the first Windows run and review:
  - `stage_config.hpp`: a project opened through a short name, mapped drive or
    linked folder got layer paths under a different folder name. Paths now stay
    under the folder that was opened; the link escape check is kept. Failed at
    91feb3a in stage_config, stage_editor_document and hybrid_asset_pipeline; also
    fixed in 163f83b and in PR 92 (f731231). One version is kept.
  - `stage_package.hpp`: exporting a stage failed for image names outside the
    Windows codepage (for example Japanese). Names stay wide again, and the
    catalog lookups in the stage and video code compare UTF-8.
  - New cases in `stage_config_test` (fails on the old code) and
    `stage_package_test`.
- [x] Removed duplicated code; no feature was removed. A scan of the 271 source
  files found 0.57% repeated lines.
  - `Core/path_within.hpp` replaces seven copies of the "is this file inside the
    project" check. The copies accepted `Assets/../../file` unless the caller
    had already resolved it; the shared one refuses it. New `path_within_test`.
  - `AppShell/play_window_view.hpp` holds the window scaling and key code that the
    platformer and Survival Horror play windows each had.
  - `image_wic.hpp`: the plain and memory-limited loaders share one decoder.
  - Deleted `Core/dx12_runtime.hpp`: never included, and `Dx12Device` with
    `register_dx12()` in `dx12_device.hpp` does the same and more.
  - The CMake and smoke test lists have one name per line, in alphabetical order.
    The single long lines had caused a conflict in almost every merge.
  - Tests run: smoke suite with MinGW under Wine, `image_wic_test`, and
    `path_within_test` with ASan/UBSan.
  - [ ] Windows PC: resize both play windows; the picture keeps its shape with
    black bars, and Esc closes the window.

## Source Quality System and engine audit (Claude's verified version, 2026-12-18)

Branch `claude-quality/source-quality-system-20261218`, stacked on PR #92. Full
record: `WindowsNext/docs/SOURCE_QUALITY_20261218.md`.

- [x] PR #92 reconciled with `claude-physics-development` 76eec65 (`9aab20c`);
  all five workflows green, full regression run 50178224276.
- [x] Source Quality System 1.0.0-claude-verified in `WindowsNext/tools/source_quality/`:
  nine sections on one shared foundation, umbrella header, CLI, one CTest per
  section plus an audit of the real tree. Read only; never deletes.
- [x] Runtime isolation: configure guard (negative-tested) and a binary scan of
  the built app (no tool code in `MTBStudioX Pro.exe`).
- [x] Repairs from the audit: one FNV-1a (12 copies), one CRC-32 (2 copies;
  stage packing 3.0× faster, byte-identical), heap read buffers in worker
  code, `(std::min)`/`(std::max)` after `<windows.h>`.
- [x] Benchmarks: `benchmarks/run_benchmarks.sh` rebuilds the Git baselines and
  runs all three (results match; up to 13.75x).
- [x] Voice pipeline moved to `mtb::audio::voice_pipeline`; the app's speech API
  and the pipeline now compile together (`voice_speech_api_coexistence_test`).
- [x] FFmpeg provider no longer leaves converted videos in %TEMP%; launch code
  shared; `clone_ffmpeg_process_test` runs it against a stand-in FFmpeg.
- [ ] Owner decision on four unreferenced headers (kept, not deleted).
