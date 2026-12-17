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

    // A replacement must not inherit parked tasks or delayed queue entries
    // from the previous definition. Rejecting an invalid replacement is atomic.
    graph.graph_id = 6U;
    if (executor.register_graph(graph) != SchedulerError::None) return 10;
    executor.set_breakpoint(6U, 10U);
    if (executor.execute_graph_tick(6U).status != TickExecutionStatus::Paused ||
        !executor.has_pending_work(6U)) return 11;

    QueuedNodeTask delayed;
    delayed.graph_id = 6U;
    delayed.node_id = 12U;
    delayed.delay_ticks = 3U;
    delayed.node_type_id = descriptor.type_id;
    if (!executor.queue().enqueue(delayed)) return 12;

    BlueprintGraphDefinition other;
    other.graph_id = 7U;
    if (executor.register_graph(other) != SchedulerError::None) return 13;
    delayed.graph_id = 7U;
    if (!executor.queue().enqueue(delayed)) return 14;
    if (executor.context().set_transient_variable(
        6U, "old", RuntimeValue(std::uint64_t{42U})) != ContextError::None ||
        executor.context().set_transient_variable(
        7U, "other", RuntimeValue(std::uint64_t{43U})) != ContextError::None) return 15;

    auto invalid = graph;
    invalid.nodes.push_back(invalid.nodes.front());
    if (executor.register_or_replace_graph(invalid) != SchedulerError::InvalidArgument ||
        !executor.has_pending_work(6U) || executor.queue().size(6U) != 1U ||
        executor.debugger().snapshot(6U).mode != DebugRunMode::Paused ||
        !executor.context().get_transient_variable(6U, "old")) return 16;

    auto replacement = graph;
    replacement.nodes.front().node_id = 20U;
    if (executor.register_or_replace_graph(replacement) != SchedulerError::None)
        return 17;
    if (executor.has_pending_work(6U) ||
        executor.debugger().snapshot(6U).mode != DebugRunMode::Running ||
        executor.context().get_transient_variable(6U, "old")) return 18;
    if (executor.queue().size(7U) != 1U ||
        !executor.context().get_transient_variable(7U, "other") ||
        !executor.debugger().has_breakpoint(6U, 10U)) return 19;

    const auto replaced = executor.execute_graph_tick(6U, true);
    if (replaced.status != TickExecutionStatus::Completed ||
        replaced.tick_number != 1U || replaced.nodes_executed != 1U ||
        replaced.trace.size() != 1U || replaced.trace.front().node_id != 20U ||
        calls != 2 || executor.has_pending_work(6U)) return 20;

    return EXIT_SUCCESS;
}
