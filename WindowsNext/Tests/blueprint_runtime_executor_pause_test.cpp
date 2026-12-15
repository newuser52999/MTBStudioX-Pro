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

    return 0;
}

