# MTBStudioX Pro WindowsNext

## Hybrid Engine — Four-Engine Suite

**Hybrid Engine** is the single shared main engine. The four specialist engines below are selectable project modes hosted by it:
1. Fighting / Beat-'em-up
2. Platformer / Metroidvania
3. Survival Horror
4. **SIM MAKE** — city building, transport networks and urban simulation (formerly Transport Tycoon)

See [Hybrid Engine Suite](docs/SIM_MAKE_ENGINE_SUITE.md) for scope, shared architecture and current status.

Windows Hybrid Engine host owns shared EngineServices and HybridProjectSession; the GUI project selector routes through that host. Graphics startup, graphics changes and shutdown are routed through the host lifecycle. Backend activation still requires registered provider adapters. Build on Windows using cmake -S WindowsNext -B build-next -A x64 then cmake --build build-next --config Release. Latest changes require CI verification. Full editors, asset decoding/import, AI execution, saves and packaging remain in progress. © 2026 MTBSTUDIOX.
