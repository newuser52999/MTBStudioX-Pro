# Hybrid Engine — Four-Engine Suite

**Hybrid Engine** is the collective suite name for the four priority game engines in MTBStudioX Pro. **SIM MAKE** is the new name of engine 4, replacing Transport Tycoon.

## Engines and build order

1. **Fighting / Beat-'em-up** — match and team-elimination runtime, character moves, combat, stage interactions and environmental finishers.
2. **Platformer / Metroidvania** — movement, collision, traversal, abilities, enemies, puzzles, transformations and world progression.
3. **Survival Horror** — classic/modern controls, camera policies, collision, inventory, keys, doors, puzzles, hazards and survival systems.
4. **SIM MAKE** *(formerly Transport Tycoon)* — city zoning, roads, routing, vehicles, passengers, citizens, public transport, economy and urban simulation.

## Shared architecture

- MTBX is the project-owned physics provider and must remain independently selectable.
- PhysX and other providers may be selected through adapters; provider selection is separate from compute/GPU backend selection.
- The host application owns rendering, asset loading, editor UI, saves and packaging. Engine foundations must not claim those integrations until connected and tested.
- Platformer, survival-horror and fighting character controllers now use the shared `stage::PhysicsBridge` callback contract. The host advances the selected provider once per frame; adapters then resolve stage contacts and synchronize positions/velocities.
- Shared input/controller profiles, scene/stage objects, asset pipelines, diagnostics and regression testing are reused where appropriate.
- `SimMakeRuntime` coordinates city-world movement, scheduled transit dispatch and daily treasury accounting through one frame/day entry point.
- `HybridProjectSession` composes project/engine selection, engine-scoped asset records and explicit AI/research opt-in; AI and research default OFF.
- Local-first/offline is the default; online features remain optional.

## Status

The first SIM MAKE integration change added composition/runtime foundations. Follow-up work adds provider-backed fighting/platformer/survival character adapters, platformer ability resources/cooldowns, survival inventory/key items, and transport daily budget accounting. A Windows x64 Release run passed all 93 initial tests. The expanded suite is currently being revalidated in CI; complete game systems, editor workflows, assets, AI, saves and end-to-end playable builds remain in progress.
