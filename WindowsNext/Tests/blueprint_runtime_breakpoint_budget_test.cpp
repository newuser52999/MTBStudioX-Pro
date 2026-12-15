#include "../Source/Core/blueprint_runtime_executor.hpp"

#include <cstdlib>
#include <iostream>

int main()
{
    using namespace mtb::blueprint;
    RuntimeExecutorOptions options;
    options.register_standard_flow_nodes = false;
    options.context_options.max_steps_per_tick = 1U;
    BlueprintRuntimeExecutor executor(options);

    int calls = 0;
    NodeDescriptor descriptor;
    descriptor.type_id = "test.single_step";
    if (executor.registry().register_node(descriptor,
        [&](const NodeInvocation&) {
            ++calls;
            return NodeDispatchOutcome::ok();
        }) != NodeRegistryError::None) return EXIT_FAILURE;

    BlueprintGraphDefinition graph;
    graph.graph_id = 5U;
    ScheduledNodeSpec node;
    node.node_id = 10U;
    node.node_type_id = descriptor.type_id;
    node.entry_point = true;
    graph.nodes.push_back(node);
    if (executor.register_graph(graph) != SchedulerError::None) return EXIT_FAILURE;

    executor.set_breakpoint(5U, 10U);
    const auto paused = executor.execute_graph_tick(5U);
    if (paused.status != TickExecutionStatus::Paused || calls != 0 ||
        executor.context().snapshot().total_steps != 0U ||
        !executor.has_pending_work(5U)) {
        std::cerr << "breakpoint consumed execution budget before node ran\n";
        return EXIT_FAILURE;
    }

    // Repeated polling while paused must not consume budget either.
    if (executor.execute_graph_tick(5U).status != TickExecutionStatus::Paused ||
        executor.context().snapshot().total_steps != 0U) return EXIT_FAILURE;

    executor.set_breakpoint(5U, 10U, false);
    executor.resume(5U);
    const auto finished = executor.execute_graph_tick(5U);
    if (finished.status != TickExecutionStatus::Completed ||
        finished.tick_number != paused.tick_number || calls != 1 ||
        executor.context().snapshot().total_steps != 1U ||
        executor.has_pending_work(5U)) return EXIT_FAILURE;

    return EXIT_SUCCESS;
}
