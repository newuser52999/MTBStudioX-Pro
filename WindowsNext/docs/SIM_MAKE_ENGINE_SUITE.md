# SIM MAKE — Four Engine Suite

**SIM MAKE** is the collective suite name for the four priority game engines in MTBStudioX Pro. It is a suite label, not a replacement for the identity of each specialist engine.

## Engines and build order

1. **Fighting / Beat-'em-up** — match and team-elimination runtime, character moves, combat, stage interactions and environmental finishers.
2. **Platformer / Metroidvania** — movement, collision, traversal, abilities, enemies, puzzles, transformations and world progression.
3. **Survival Horror** — classic/modern controls, camera policies, collision, inventory, keys, doors, puzzles, hazards and survival systems.
4. **Transport Tycoon** — city zoning, roads, routing, vehicles, passengers, citizens, public transport, economy and urban simulation.

## Shared architecture

- MTBX is the project-owned physics provider and must remain independently selectable.
- PhysX and other providers may be selected through adapters; provider selection is separate from compute/GPU backend selection.
- The host application owns rendering, asset loading, editor UI, saves and packaging. Engine foundations must not claim those integrations until connected and tested.
- Shared input/controller profiles, scene/stage objects, asset pipelines, diagnostics and regression testing are reused where appropriate.
- Local-first/offline is the default; online features remain optional.

## Status

The first SIM MAKE integration change adds composition/runtime foundations and regression tests. The Windows x64 Release CI run passed all 93 registered tests. Provider-driven character movement, complete game systems, editor workflows and end-to-end playable builds remain in progress.
