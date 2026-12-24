# MTBStudioX Pro — Blueprint Studio Specification

Status: approved product direction; implementation and integration are pending verification.

## 1. Approved design decisions

| Area | Approved decision |
| --- | --- |
| Blueprint execution | Both interpreted graphs and native C++-compiled graphs |
| Scope | All studios plus shared Core |
| AI assistance | Optional; never required to create, edit, compile or run a graph |
| Code editing | Visual nodes plus editable C++ integration |

These decisions define the product direction. They do not imply that the features are already implemented.

## 2. Product purpose

Blueprint Studio is one shared visual-logic system for MTBStudioX Pro. It provides a node graph editor and graph runtime that can be reused by Game, 3D Asset, Animation, Movie and Simulation projects, with studio-specific node libraries. Shared Core nodes and services should be implemented once rather than duplicated in each studio.

## 3. Execution and code model

- Support an interpreted graph execution path for iteration and debugging.
- Support a native C++ compilation path for production performance.
- Define one versioned graph model and consistent node semantics for both paths.
- Provide explicit compile diagnostics and report unsupported nodes; never silently change graph behaviour between execution modes.
- Expose approved C++ functions and services as typed nodes.
- Allow developers to open and edit the corresponding C++ implementation where source is available.
- Preserve graph-to-code and code-to-graph boundaries clearly; do not promise automatic round-trip conversion of arbitrary C++ into visual graphs.

## 4. Shared graph foundations

- Typed nodes, pins and connections with validation.
- Events, execution flow, branches, loops and sequence nodes.
- Typed variables, functions, reusable graph groups/macros and graph references.
- Timelines, state machines and asynchronous/task nodes where supported.
- Searchable node palette, categories, favourites and contextual node properties.
- Graph copy/paste, duplication, grouping, zoom, pan, selection and multi-tab editing.
- Undo/redo, autosave, versioned save/load, migration and recovery.
- Diagnostics for disconnected required pins, incompatible types, missing references, cycles where prohibited, and invalid execution paths.
- Debug stepping, breakpoints, live variable inspection, execution tracing and node-level performance profiling.
- Import/export of reusable graph assets with dependency and version checks.

## 5. Studio node libraries

### Game
Player input, gameplay events, AI, combat, inventory, quests, physics interactions, networking and game-state logic.

### 3D Asset
Procedural geometry, mesh operations, material and texture operations, modifiers, rigging and asset-generation workflows.

### Animation
Animation state machines, blending, transitions, motion control, facial animation and lip-sync integration.

### Movie
Timeline events, compositing, visual effects, transitions, media operations and audio automation.

### Simulation
Physics events, environment conditions, vehicles, weather, simulation rules and data collection.

Studio-specific nodes must call shared Core services through documented interfaces. A node must not claim a capability until its backing service is integrated and tested.

## 6. Optional AI assistance

- AI assistance is optional and can be disabled per user or project.
- AI may draft graphs from natural-language descriptions, explain selected graphs, suggest fixes and generate node documentation.
- AI-generated changes must be previewed as a diff and explicitly accepted before modifying a project.
- Validate generated graphs with the same deterministic validator/compiler as manually authored graphs.
- Local-first provider routing; online use follows the existing explicit-approval policy.
- Blueprint authoring, editing, compilation and execution must remain usable without an AI provider.

## 7. GUI layout requirements

- Top toolbar: file, edit, build/compile, debug and run controls.
- Left panel: searchable node library and graph/project browser.
- Centre: large editable graph canvas.
- Right panel: selected node, pin and variable properties.
- Bottom panel: compiler output, validation errors, warnings, debug log and profiler.
- Multiple graph tabs and resizable/hideable panels.
- Editable text fields, copy/paste, keyboard shortcuts, zoom/pan and context menus.
- Clear visual distinction between execution wires, data wires, errors, breakpoints and disabled nodes.

## 8. Non-functional requirements

- Deterministic graph validation and execution semantics.
- Versioned, recoverable graph persistence.
- Safe handling of untrusted imported graphs; no arbitrary native code execution merely by opening a graph.
- Explicit permission/build boundaries for native C++ compilation and execution.
- Cancellation and bounded resource use for long-running graph tasks.
- Unit, integration, serialization, migration, interpreter/compiler parity and performance tests.
- No silent online fallback for optional AI services.

## 9. Development task list and ownership

### Codex — shared Core and focused tests
- [ ] Audit existing graph, scripting, event, serialization and Core service interfaces before adding new abstractions.
- [ ] Define versioned graph document and typed node/pin/connection data contracts.
- [ ] Implement graph validation and diagnostics helpers.
- [ ] Implement deterministic interpreted execution core and cancellation/resource limits.
- [ ] Add graph persistence, schema migration and recovery helpers.
- [ ] Add C++ node registration/typed service bridge contracts.
- [ ] Add focused tests for graph validity, execution order, data typing, cancellation, persistence and migration.
- [ ] Add interpreter-versus-compiled parity fixtures once the compiled backend is integrated.

### Claude — application architecture, GUI and build integration
- [ ] Design and implement Blueprint Studio graph canvas and node/property panels.
- [ ] Integrate graph tabs, node search, editing, copy/paste, undo/redo and panel layout.
- [ ] Own CMake, compiler toolchain and native graph compilation integration.
- [ ] Connect compile/run/debug controls to the shared Core interfaces.
- [ ] Integrate studio-specific node palettes and project workflows.
- [ ] Connect optional AI graph assistance with preview/approval and local-first routing.
- [ ] Verify Windows GUI behaviour, C++ compilation, runtime execution and packaging.

### Joint integration and release gates
- [ ] Agree stable graph and node ABI/API contracts before parallel implementation overlaps.
- [ ] Verify interpreted and compiled modes produce equivalent results for supported nodes.
- [ ] Verify save/reopen/recovery and graph version migration.
- [ ] Verify optional AI can be disabled without losing core functionality.
- [ ] Run focused tests, full regression, Windows x64 build and manual GUI checks.
- [ ] Update this specification and BUILD_CHECKLIST.md with actual commits, test evidence and unresolved blockers.

## 10. Acceptance criteria

Blueprint Studio is not complete until users can create, edit, save, reopen, validate, debug and run a representative graph in both supported execution modes; use shared Core nodes from each studio; edit supported C++ integrations; disable AI entirely; and pass automated plus Windows GUI verification.
