#include "../Source/Core/blueprint_runtime_executor.hpp"

int main()
{
    using namespace mtb::blueprint;

    BlueprintNodeRegistry registry;
    BlueprintExecutionHooks hooks;
    RuntimeExecutorOptions options;
    options.register_standard_flow_nodes = false;

    BlueprintRuntimeExecutor executor(registry, hooks, options);

    executor.pause(42U, 7U);
    const DebuggerSnapshot paused = hooks.debugger().snapshot();
    if (paused.graph_id != 42U ||
        paused.current_node != 7U ||
        paused.mode != DebugRunMode::Paused) {
        return 1;
    }

    executor.resume(42U);
    const DebuggerSnapshot resumed = hooks.debugger().snapshot();
    if (resumed.graph_id != 42U ||
        resumed.mode != DebugRunMode::Running) {
        return 2;
    }

    executor.stop(42U);
    const DebuggerSnapshot stopped = hooks.debugger().snapshot();
    const auto events = hooks.debugger().events_for(42U);
    if (stopped.graph_id != 42U ||
        stopped.mode != DebugRunMode::Paused ||
        stopped.current_node != 0U ||
        events.empty() ||
        events.back().kind != DebugEventKind::GraphStopped) {
        return 3;
    }

    // Resetting some other graph must not resume the graph just stopped.
    executor.reset_graph_runtime_state(99U);
    if (hooks.debugger().snapshot().graph_id != 42U ||
        hooks.debugger().snapshot().mode != DebugRunMode::Paused) return 4;

    executor.reset_graph_runtime_state(42U);
    if (hooks.debugger().snapshot().mode != DebugRunMode::Running) return 5;

    // Reset must discard the previous node even while running, and must
    // preserve other graph modes, user breakpoints and retained event history.
    executor.pause(42U, 7U);
    executor.set_breakpoint(42U, 7U);
    executor.pause(99U, 8U);
    const auto old_events = hooks.debugger().events_for(42U).size();
    executor.reset_graph_runtime_state(42U);
    const auto cleared = hooks.debugger().snapshot(42U);
    const auto other = hooks.debugger().snapshot(99U);
    if (cleared.mode != DebugRunMode::Running || cleared.current_node != 0U)
        return 6;
    if (other.mode != DebugRunMode::Paused || other.current_node != 8U ||
        hooks.debugger().snapshot().graph_id != 99U) return 7;
    if (!hooks.debugger().has_breakpoint(42U, 7U) ||
        hooks.debugger().events_for(42U).size() != old_events) return 8;

    executor.resume(42U);
    {
        auto execution = hooks.begin_node(42U, 9U);
        (void)execution;
    }
    executor.reset_graph_runtime_state(42U);
    if (hooks.debugger().snapshot(42U).current_node != 0U ||
        hooks.debugger().snapshot().graph_id != 0U ||
        hooks.debugger().snapshot().mode != DebugRunMode::Running) return 9;

    // A reused graph still honours a retained breakpoint; clearing an
    // unknown graph is harmless and does not move the debugger selection.
    if (!hooks.before_node(42U, 7U)) return 10;
    executor.reset_graph_runtime_state(123U);
    if (hooks.debugger().snapshot().graph_id != 42U ||
        hooks.debugger().snapshot(42U).mode != DebugRunMode::Paused) return 11;
    return 0;
}

