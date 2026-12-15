#include "../Source/Core/blueprint_event_dispatcher.hpp"

#include <cstdlib>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <vector>

int main()
{
    using namespace mtb::blueprint;
    EventDispatcherOptions options;
    options.max_event_cascade_depth = 2U;
    BlueprintEventDispatcher dispatcher(options);
    BlueprintRuntimeEvent event;
    event.event_name = "cascade";
    std::vector<std::uint32_t> depths;
    EventDispatchStatus blocked = EventDispatchStatus::Dispatched;
    const auto id = dispatcher.subscribe_callback(
        event.event_name, [&](const BlueprintRuntimeEvent& received) {
            depths.push_back(received.event_depth);
            // Keep original test finite even on the broken implementation.
            if (depths.size() < 6U) {
                const auto report = dispatcher.publish(event);
                if (report.status == EventDispatchStatus::DepthLimitExceeded)
                    blocked = report.status;
            }
        });
    if (!id || dispatcher.publish(event).status != EventDispatchStatus::Dispatched ||
        depths != std::vector<std::uint32_t>{0U, 1U, 2U} ||
        blocked != EventDispatchStatus::DepthLimitExceeded ||
        dispatcher.snapshot().total_depth_blocked != 1U) {
        std::cerr << "recursive publish bypasses cascade budget\n";
        return EXIT_FAILURE;
    }

    // A fresh root is independent of the preceding cascade.
    dispatcher.clear();
    depths.clear();
    const auto root = dispatcher.subscribe_callback(
        event.event_name, [&](const BlueprintRuntimeEvent& received) {
            depths.push_back(received.event_depth);
            throw std::runtime_error("callback failure");
        });
    if (!root || dispatcher.publish(event).status != EventDispatchStatus::Failed ||
        dispatcher.publish(event).status != EventDispatchStatus::Failed ||
        depths != std::vector<std::uint32_t>{0U, 0U}) return EXIT_FAILURE;

    // Caller-supplied depth can increase, never reduce, the effective depth.
    dispatcher.clear();
    const auto check = dispatcher.subscribe_callback(
        event.event_name, [&](const BlueprintRuntimeEvent& received) {
            depths.push_back(received.event_depth);
        });
    depths.clear();
    event.event_depth = 2U;
    if (!check || dispatcher.publish(event).status != EventDispatchStatus::Dispatched ||
        depths != std::vector<std::uint32_t>{2U}) return EXIT_FAILURE;
    event.event_depth = 3U;
    if (dispatcher.publish(event).status != EventDispatchStatus::DepthLimitExceeded)
        return EXIT_FAILURE;

    // Cross-dispatcher calls also consume the synchronous cascade budget.
    BlueprintEventDispatcher a(options), b(options);
    event.event_depth = 0U;
    std::vector<std::uint32_t> cross_depths;
    EventDispatchStatus cross_block = EventDispatchStatus::Dispatched;
    const auto a_id = a.subscribe_callback(event.event_name,
        [&](const BlueprintRuntimeEvent& received) {
            cross_depths.push_back(received.event_depth);
            if (cross_depths.size() < 6U) {
                const auto report = b.publish(event);
                if (report.status == EventDispatchStatus::DepthLimitExceeded)
                    cross_block = report.status;
            }
        });
    const auto b_id = b.subscribe_callback(event.event_name,
        [&](const BlueprintRuntimeEvent& received) {
            cross_depths.push_back(received.event_depth);
            if (cross_depths.size() < 6U) (void)a.publish(event);
        });
    if (!a_id || !b_id || a.publish(event).status != EventDispatchStatus::Dispatched ||
        cross_depths != std::vector<std::uint32_t>{0U, 1U, 2U} ||
        cross_block != EventDispatchStatus::DepthLimitExceeded) return EXIT_FAILURE;

    // The normalized depth is propagated to a queued node, not just callbacks.
    BlueprintExecutionQueue queue;
    BlueprintEventDispatcher routed(options);
    const auto node_id = routed.subscribe_node("node", 1U, 2U, "test");
    BlueprintRuntimeEvent node_event;
    node_event.event_name = "node";
    EventDispatchStatus route_status = EventDispatchStatus::Failed;
    const auto route_id = routed.subscribe_callback(event.event_name,
        [&](const BlueprintRuntimeEvent&) {
            route_status = routed.publish(node_event, &queue).status;
        });
    if (!node_id || !route_id ||
        routed.publish(event).status != EventDispatchStatus::Dispatched ||
        route_status != EventDispatchStatus::Dispatched) return EXIT_FAILURE;
    const auto task = queue.try_dequeue();
    if (!task || task->depth != 1U) return EXIT_FAILURE;

    // Increment past the largest representable event depth must not wrap to zero.
    EventDispatcherOptions widest;
    widest.max_event_cascade_depth = (std::numeric_limits<std::uint32_t>::max)();
    BlueprintEventDispatcher edge(widest);
    EventDispatchStatus edge_status = EventDispatchStatus::Dispatched;
    const auto edge_id = edge.subscribe_callback(event.event_name,
        [&](const BlueprintRuntimeEvent& received) {
            if (received.event_depth == widest.max_event_cascade_depth) {
                BlueprintRuntimeEvent child;
                child.event_name = event.event_name;
                edge_status = edge.publish(child).status;
            }
        });
    event.event_depth = widest.max_event_cascade_depth;
    if (!edge_id || edge.publish(event).status != EventDispatchStatus::Dispatched ||
        edge_status != EventDispatchStatus::DepthLimitExceeded) return EXIT_FAILURE;

    return EXIT_SUCCESS;
}
