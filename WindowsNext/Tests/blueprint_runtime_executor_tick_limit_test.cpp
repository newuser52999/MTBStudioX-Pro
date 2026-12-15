#include "../Source/Core/blueprint_runtime_executor.hpp"

int main()
{
    using namespace mtb::blueprint;

    RuntimeExecutorOptions options;
    options.register_standard_flow_nodes = false;
    options.context_options.max_ticks = 1U;

    BlueprintRuntimeExecutor executor(options);
    BlueprintGraphDefinition graph;
    graph.graph_id = 77U;

    if (executor.register_graph(graph) != SchedulerError::None) {
        return 1;
    }

    const GraphTickResult first = executor.execute_graph_tick(77U);
    if (first.status != TickExecutionStatus::Completed ||
        first.tick_number != 1U) {
        return 2;
    }

    const auto before = executor.snapshot();
    const GraphTickResult second = executor.execute_graph_tick(77U);
    const auto after = executor.snapshot();

    if (second.status != TickExecutionStatus::BudgetExceeded ||
        second.tick_number != 0U ||
        second.stop_reason != "Execution context tick limit exceeded") {
        return 3;
    }

    // A rejected tick must not advance executor/scheduler tick accounting.
    if (after.total_ticks_executed != before.total_ticks_executed ||
        after.total_ticks_executed != 1U) {
        return 4;
    }

    if (executor.has_pending_work(77U)) {
        return 5;
    }

    return 0;
}
