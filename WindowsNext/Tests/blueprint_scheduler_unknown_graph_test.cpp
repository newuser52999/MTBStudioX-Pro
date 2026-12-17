#include "../Source/Core/blueprint_graph_scheduler.hpp"

#include <cstdlib>
#include <iostream>

int main()
{
    using namespace mtb::blueprint;
    BlueprintExecutionQueue queue;
    BlueprintGraphScheduler scheduler;

    QueuedNodeTask delayed;
    delayed.graph_id = 61U;
    delayed.node_id = 1U;
    delayed.delay_ticks = 1U;
    if (!queue.enqueue(delayed)) return EXIT_FAILURE;

    // Unknown graph must not advance delays or wake queued tasks.
    const auto rejected = scheduler.begin_tick(61U, queue);
    if (rejected.tick_number != 0U || rejected.delayed_woken_count != 0U ||
        queue.ready_size() != 0U || queue.size(61U) != 1U) {
        std::cerr << "unknown graph tick advanced pending task\n";
        return EXIT_FAILURE;
    }

    BlueprintGraphDefinition graph;
    graph.graph_id = 61U;
    ScheduledNodeSpec node;
    node.node_id = 1U;
    node.node_type_id = "test.node";
    graph.nodes.push_back(node);
    if (scheduler.register_graph(graph) != SchedulerError::None) return EXIT_FAILURE;

    const auto no_advance = scheduler.begin_tick(61U, queue, false);
    if (no_advance.tick_number != 1U || no_advance.delayed_woken_count != 0U ||
        queue.ready_size() != 0U) return EXIT_FAILURE;

    const auto accepted = scheduler.begin_tick(61U, queue);
    if (accepted.tick_number != 2U || accepted.delayed_woken_count != 1U ||
        queue.ready_size() != 1U) return EXIT_FAILURE;
    const auto result = queue.try_dequeue(61U);
    if (!result || result->node_id != 1U || result->delay_ticks != 0U)
        return EXIT_FAILURE;

    return EXIT_SUCCESS;
}
