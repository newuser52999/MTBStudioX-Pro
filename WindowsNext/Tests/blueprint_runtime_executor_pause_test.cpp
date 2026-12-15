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
    const DebugSnapshot paused = hooks.debug_snapshot(42U);
    if (paused.graph_id != 42U ||
        paused.current_node != 7U ||
        paused.mode != DebugRunMode::Paused ||
        !paused.pause_all_nodes) {
        return 1;
    }

    executor.resume(42U);
    const DebugSnapshot resumed = hooks.debug_snapshot(42U);
    if (resumed.graph_id != 42U ||
        resumed.mode != DebugRunMode::Running ||
        resumed.pause_all_nodes) {
        return 2;
    }

    executor.stop(42U);
    const DebugSnapshot stopped = hooks.debug_snapshot(42U);
    if (stopped.mode != DebugRunMode::Stopped ||
        !stopped.pause_all_nodes) {
        return 3;
    }

    return 0;
}
