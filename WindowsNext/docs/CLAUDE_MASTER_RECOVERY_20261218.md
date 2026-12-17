# MTBStudioX Pro — owner master handoff recovery, 18 December 2026
The scheduled comprehensive audit did not execute. This is a requirements recovery and actionable supplement to CLAUDE_SIX_STREAM_HANDOFF_20261217.md, not proof of implementation or a complete live retrospective. Claude: inspect current refs, PRs, CI, issue 14, PARALLEL_WORK.md and BUILD_CHECKLIST.md before integration. Preserve existing source and tests; no blind merges, renames or deletions.

## 1 Core/Blueprint
One MTB Hybrid Engine, shared AssetDatabase, Blueprint, Media Timeline, Hybrid Merge (verify name), unified runtime. Eleven Blueprint modules reported passing historically; seven runtime foundations and 14/14 tests reported, exact source and resource budget/capability gate need recovery.
## 2 Stage/World
Recover all approved presets: ice, glass, jungle, mangrove, farmland, metallic, irrigation, lakes, rivers, moon, space, islands, volcanoes, tundra, wetlands, shrublands, valleys, orchards, hot springs, temples, city, town, medieval, caves, clouds, fog, mountains, cliffs, plains, boats, rice terraces, canyon, mushrooms, gardens, waterfalls, planets, beach, fjords, country sets, biomes, fantasy. Terrain/climate/water/vegetation/navigation, collision, lighting, spawns, interactive objects. Dedicated Fighter Stage Generator. In-game creators where approved, standalone runtime assets without editor/source dependency.
## 3 Character/Asset
Character Generator/building, fighters, models, rigs, animation, voices, customization, shared catalog, import and persistence; in-game creator where approved.
## 4 Voice/Audio
Voice Generator, dialogue editor, cutscenes, VLC provider, local/online/hybrid approval, no paid APIs. Recover reported audio buffer, playback, dialogue scheduling/serialization, WAV, queue, provider, cache tests.
## 5 Clone
Universal Clone Engine: independent Studio ReCreate and Studio ReEdit, full/selective across all studios. Preserve original project data during audit. Version-aware migration, reject ambiguity, no duplicate storage or destructive cleanup.
## 6 Graphics/LSR
MTB LSR/Pro (Light Shadow Render). RenderMode Rasterization/RayTracing/Hybrid/PathTracing. Independently selectable HDR10, ray tracing, character ray tracing, path tracing, GI, shadows, reflections, refraction, AO, SSS, caustics, particles, denoising, temporal accumulation, bounce/sample controls, monitoring, hardware/software fallback, up/downscaling, dynamic resolution, automatic optimization/custom profiles. 720p–12K/custom, offline versus realtime. Requested targets FSR 4.1.2, spatial/temporal reconstruction, optional frame generation, DLSS 5 consideration only supported hardware, no CUDA dependency; DX12 Agility 1.621, SM6.10, Vulkan 1.3.296, OpenGL 4.6/4.5 fallback, HLSL/DXR, GLSL/SPIR-V. Verify availability/licences. Mesh shaders/VRS/LOD/culling/streaming/render graph/cache proposals require approval/status trace. DimensionMode legacy D2=0,D2_5=1,D2_6=2,D2_7=3,D2_8=4,D2_9=5,D3=6,D2_2=7; preserve 1D/4D later scope, verify semantics. OpenGL fake-driver 37 tests reported, hardware unverified.
## 7 MTBX
Former MtbPhysics: V1 stable/V2 Pro/V3 Evolution. Native provider, optional PhysX adapter, DX12/Vulkan compute, AMD HIP gfx1150 target, CPU fallback. Rigid/soft bodies, cloth/rope, destruction, terrain deformation, fluids/particles, vehicle physics, springs/damping. Historical 12kHz substeps distinct from 120Hz scheduler. Exclude ball demos from product.
## 8 AMD/NPU
Real capability detection and execution, CPU/GPU/UMA budgets, explicit fallback, telemetry, no fake acceleration. Prior NPU stack #86–89 reported CPU execution and inventory, not actual NPU placement. Verify current evidence.
## 9 Six distinct profiles
AAA Racing: street/circuit/rally/drag/oval/kart/offroad/antigravity, track/vehicle creators, arcade/sim, tuning, AI/career/multiplayer/replay.
Survival Horror: first/third person, creatures, evasion, puzzles, scarcity, coop.
Platformer/Metroidvania: parallax/transitions, transformations, cinematic puzzles, companions, rescue/stealth/escort, robots/magic/bosses/physics.
Beat ’em Up/Fighting: custom fighters, combos/finishers/hitboxes/AI/multiplayer/stages.
SIM MAKE: city, transport, business, farming, aggregate population/economics/inflation/supply chains. Latest owner correction excludes individual family-life simulation. Preserve shared character/asset functionality. No second transport engine.
AAA FPS: distinct from horror. Recover mtbx_fps_player_controller.hpp/.cpp, High Mobility/Doom/Arena/Tactical presets, 120Hz, health/shield/armour, flight/boost/hyper-speed, rock/rope climbing, FOV/recoil/headbob/interpolation/determinism, 30 supplied test suites execution unverified. Recover remaining original details; proposals separately.
## 10 Animation/Movie
Five studios Game, 3D Asset, Animation, Movie, Simulation. Shared animation, cinematic timeline, voice and assets, standalone publishing.
## 11 UI and mandatory universal systems
MUIIM (MTB Universal Input & Interaction Manager), MUNMM (MTB Universal Networking & Multiplayer Manager), universal settings/testing lab mandatory built-in/preconfigured; user-selectable controls distinct from optional hardware/providers. Preserve keyboard remap API, XInput dynamic four-slot polling/disconnect, all controller families, fight sticks/Hitbox/wheels/pedals/flight sticks/touch/gyro, prompts/accessibility/conflicts/record/replay/diagnostics. P1–P4 shared/split screen horizontal/vertical/custom, independent cameras/HUDs/assignments/profiles/join-leave, mixed online; Pro dedicated/P2P/prediction/lag compensation/persistent worlds. Recover Dec16 viewport manager odd-pixel partition, HUD safe areas, camera/seat mapping, render scale, HDR10/FSR flags, D3D12 helpers. Preserve editor panels.
## 12 Runtime
Shared runtime, editor-to-runtime handoff, save/load/recovery, local-first; online fallback only explicit approval. No editor/source dependency for players.
## 13 Integration
Inspect existing implementations before creating replacements. Claude owns AppShell/Editor/CMake/CI/packaging. C++17 legacy, isolated C++20 new code. Preserve ownership.
## 14 Testing
Distinguish design, supplied source, committed, compiled, tested, integrated, hardware verified. Historical reported tests not current release evidence. Run strict builds, regressions, sanitizers, Windows hardware gates. Recover exact source hashes and tests.
## 15 Cleanup
Professional audit: remove only proven dead code, reconcile competing drafts, preserve recovery history and working features. Recent actual commits: PR #91 route reuse 57322350a95a89d1e5ee98469090f28254291dd2 and regression draft 0e2e6fcebf479622523e5b8c33eca4574741cedd. Single transaction branch codex/sim-make-single-transaction-20261217 commits d45bbdee65b5f7258b4769f0cb125cf08c460115 and 9e8b8fcf9a362fde1a83ccb9c9504722d79b3d06 consolidate staged movement and dispatch; compilation/readback/PR pending. Review alongside #33, not duplicate. These commits are from prior confirmed tool results, not freshly verified in this recovery.
## 16 Performance
Measure before/after CPU/GPU/UMA, allocations, frame latency, build size, streaming, startup. No claimed speedup without benchmarks. One authoritative system per responsibility.
## 17 Packaging
MTBStudioX and MTBStudioX Pro; Windows installer, component selection, portable ZIP, standalone exports without source. Free commercially compatible dependencies; verify notices and redistribution. Windows/Linux/Steam Deck/Android/consoles subject to approvals and SDK access.
## 18 Release
Exclude medical research and ball demos. Verify clean build, install, launch, save/recover, export and standalone runtime. Copyright © 2026 MTBSTUDIOX — MTBSTUDIOX PRO. All rights reserved.
## Required next audit
Retrospective Dec7–17 inclusive, earlier where needed. For every feature/option record approved vs proposed, source path/hash, implementation status, dependencies, hardware gate, default/toggle, tests. Recover original specs and prior supplied code; latest owner corrections supersede conflicts. Inspect live branches, PR chains, CI, issue14 and coordination files. Record blockers and prioritized repair/build/wire tasks. This document preserves requirements but does not claim exhaustive recovery, current implementation verification, or direct delivery to Claude.
