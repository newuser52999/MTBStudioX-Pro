# Blueprint Core compatibility handoff — 2026-12-15

## Scope and ownership
This branch is based on `codex/windows-integrated` and changes only the recovered Blueprint Core modules and their focused tests. It does not change:
- `blueprint_debugger.hpp`
- `blueprint_execution_hooks.hpp`
- `blueprint_profiler.hpp`
- `blueprint_executor.hpp`
- `blueprint_graph_document.hpp`
- `blueprint_graph_serialization.hpp`
- AppShell, Editor, CMake, workflows, packaging, or any Claude-owned branch.

The three debugger/profiler/hooks headers remain the versions already present on the base branch.

## Recovered modules
- Execution context
- Node registry
- Execution queue
- Graph scheduler
- Flow control
- Runtime executor
- Event dispatcher
- Execution validation

## Compatibility repair
The recovered runtime executor originally targeted a newer hooks facade. It has been adapted to the existing application-owned hooks API:
- graph pause uses `hooks_.pause(graph, node)`;
- debugger state is read through `hooks_.debugger().snapshot()`;
- node dispatch uses the existing three-argument `hooks_.execute_node(graph, node, callback)`;
- graph completion calls `hooks_.graph_tick_finished(graph)`;
- stop state is tracked by the runtime executor rather than requiring a new debugger enum value.

This adaptation is intentionally confined to `blueprint_runtime_executor.hpp`; no protected debugger/hooks/profiler header was edited.

## Focused test sources
- Execution context: `blueprint_execution_context_test.cpp`, `blueprint_execution_context_regression_test.cpp`
- Node registry: `blueprint_node_registry_test.cpp`, `blueprint_node_registry_regression_test.cpp`
- Flow control: `blueprint_flow_budget_unlimited_test.cpp`, `blueprint_flow_control_switch_loop_gate_test.cpp`, `blueprint_flow_registration_test.cpp`
- Runtime executor: `blueprint_runtime_executor_pause_test.cpp`, `blueprint_runtime_executor_tick_limit_test.cpp`
- Event dispatcher: `blueprint_event_scheduler_safety_test.cpp`
- Execution validation: `blueprint_validation_capacity_test.cpp`
- Supporting queue/scheduler: `blueprint_execution_queue_test.cpp`, `blueprint_graph_scheduler_test.cpp`

## Verification status
No local compiler run has yet been performed against this clean compatibility branch. The existing Windows smoke workflow does not register these Blueprint tests. Claude must register the focused tests using a C++20 target and run MSVC build + CTest. Do not claim these tests passed until that run exists.

No merge requested.