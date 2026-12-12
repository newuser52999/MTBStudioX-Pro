# Hybrid Engine — Four-Engine Suite

**Hybrid Engine** is the one shared main engine inside MTBStudioX Pro. It owns common graphics, rendering, physics-provider, project-session, asset-catalog and AI-policy services. The four specialist engines below run as selectable project modes under this single host. **SIM MAKE** is engine 4, replacing Transport Tycoon.

## Main engine architecture\n\n`mtb::hybrid::HybridEngine` is the shared runtime owner. It composes `EngineServices` and `HybridProjectSession`, starts and shuts down shared services, applies graphics-provider changes, and validates physics-provider selection independently from the MTBX V1/V2/V3 preference. Specialist engine selection never creates a second graphics or physics host.\n\n```text\nMTBStudioX Pro application\n└── Hybrid Engine (one shared host)\n    ├── Fighting / Beat-'em-up\n    ├── Platformer / Metroidvania\n    ├── Survival Horror\n    └── SIM MAKE\n```\n\n## Four specialist engines and build order

1. **Fighting / Beat-'em-up** — match and team-elimination runtime, character moves, combat, stage interactions and environmental finishers.
2. **Platformer / Metroidvania** — movement, collision, traversal, abilities, enemies, puzzles, transformations and world progression.
3. **Survival Horror** — classic/modern controls, camera policies, collision, inventory, keys, doors, puzzles, hazards and survival systems.
4. **SIM MAKE** *(formerly Transport Tycoon)* — city zoning, roads, routing, vehicles, passengers, citizens, public transport, economy and urban simulation.

## Shared architecture

- MTBX is the project-owned physics provider and must remain independently selectable.
- PhysX and other providers may be selected through adapters; provider selection is separate from compute/GPU backend selection.
- The Hybrid Engine host owns shared graphics-provider lifecycle, project session and shared service registries. Asset decoding/import, full editor workflows, saves and packaging remain separate integrations until connected and tested.
- Platformer, survival-horror and fighting character controllers now use the shared `stage::PhysicsBridge` callback contract. The host advances the selected provider once per frame; adapters then resolve stage contacts and synchronize positions/velocities.
- Shared input/controller profiles, scene/stage objects, asset pipelines, diagnostics and regression testing are reused where appropriate.
- `SimMakeRuntime` coordinates city-world movement, scheduled transit dispatch and daily treasury accounting through one frame/day entry point.
- `HybridProjectSession` composes project/engine selection, engine-scoped asset records and explicit AI/research opt-in; AI and research default OFF.\n- `HybridEngine` is now the single owner used by the Windows app for shared service registries, project session, graphics startup/change and shutdown.
- `HybridAssetPipeline` is owned by the main `HybridEngine`; it records imports in the active project catalog, runs decoding asynchronously, and commits Imported/Failed state plus the returned content hash when polled. The decoder remains a pluggable callback, so format-specific decoders must be supplied by the relevant asset provider.
- `hybrid_project_persistence.hpp` provides versioned `MTBHYBRID` project save/load for project setup, specialist-engine selection, asset records and hashes, and AI/research policy/source metadata. Loading validates into a temporary session and only replaces the active project on complete success; the main host blocks project replacement/engine switching while an asset decode is in flight.
- `hybrid_project_files.hpp` adds filesystem project save/load with temporary-file writes, atomic replacement, three rotating backups by default, and a 64 MiB default load limit. Windows GUI Save/Load buttons use `.mtbx` files; a successfully loaded project updates the active engine and project-name controls. Shutdown automatically saves back to the opened project path; creating a new project clears that path to prevent accidental overwrite. The project file APIs and UI are covered by Windows CI tests.
- Windows app timer 4 writes a rotating recovery checkpoint every 60 seconds beside the active project (`.autosave.mtbx`, with two backups). The Recover Autosave button restores that checkpoint transactionally while preserving the main project path; the user can then explicitly save to promote the recovered state. Recovery timer is stopped during shutdown.
- `HybridInputRouter` is owned by `HybridEngine` and receives the four normalized controller states from the Windows input polling loop. It routes per-project player input for Fighting (up to four local players), Platformer, Survival Horror and SIM MAKE (one local player each), applies configurable deadzones/button masks, validates finite axis/trigger values, and clears inactive player slots. A cross-engine regression test covers all four specialist selections and invalid input.
- `audio_service.hpp` adds a shared pluggable audio service owned by `HybridEngine`: output-device enumeration/selection, validated sample formats, start/stop lifecycle, master gain, finite interleaved PCM submission and graceful no-backend state. Shutdown stops audio before shared engine services. A fake-backend regression test covers device filtering, lifecycle, PCM validation and absent-device behavior. A concrete Windows WASAPI output backend and per-engine sound-event/content routing are still required before audible playback is available.
- Local-first/offline is the default; online features remain optional.

## Status

The first SIM MAKE integration change added composition/runtime foundations. Follow-up work adds provider-backed fighting/platformer/survival character adapters, platformer ability resources/cooldowns, survival inventory/key items, and transport daily budget accounting. A Windows x64 Release run passed all 93 initial tests. The expanded suite is currently being revalidated in CI; complete game systems, editor workflows, assets, AI, saves and end-to-end playable builds remain in progress.
