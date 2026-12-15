#include "../Source/Core/blueprint_execution_hooks.hpp"

#include <cstddef>
#include <cstdlib>
#include <stdexcept>

int main()
{
    using namespace mtb::blueprint;

    BlueprintExecutionHooks hooks(16U, 0.5, 8U);
    constexpr GraphId graph = 42U;
    constexpr NodeId node = 7U;

    if (hooks.before_node(graph, node)) {
        return EXIT_FAILURE;
    }

    {
        auto execution = hooks.begin_node(graph, node);
        if (execution.failed()) {
            return EXIT_FAILURE;
        }
        execution.mark_failed();
    }

    const auto events = hooks.debugger().events_for(graph);
    if (events.size() != 2U ||
        events[0].kind != DebugEventKind::NodeStarted ||
        events[1].kind != DebugEventKind::NodeFailed ||
        !events[1].has_error ||
        events[0].sequence >= events[1].sequence) {
        return EXIT_FAILURE;
    }

    NodeProfile profile;
    if (!hooks.profiler().find(graph, node, profile) ||
        profile.calls != 1U ||
        profile.failures != 1U ||
        profile.total_ms < 0.0) {
        return EXIT_FAILURE;
    }

    if (!hooks.debugger().add_breakpoint(graph, node) ||
        !hooks.before_node(graph, node)) {
        return EXIT_FAILURE;
    }

    if (!hooks.debugger().remove_breakpoint(graph, node)) {
        return EXIT_FAILURE;
    }
    hooks.resume(graph);
    if (hooks.before_node(graph, node)) {
        return EXIT_FAILURE;
    }

    hooks.step_node(graph);
    {
        auto execution = hooks.begin_node(graph, node);
    }

    if (hooks.debugger().snapshot().mode != DebugRunMode::Paused) {
        return EXIT_FAILURE;
    }

    hooks.step_graph(graph);
    hooks.graph_tick_finished(graph);
    if (hooks.debugger().snapshot().mode != DebugRunMode::Paused) {
        return EXIT_FAILURE;
    }

    hooks.stop(graph);
    if (hooks.debugger().snapshot().mode != DebugRunMode::Paused) {
        return EXIT_FAILURE;
    }

    // Exceptions escaping a node scope must be recorded as node failures.
    constexpr GraphId throwing_graph = 43U;
    constexpr NodeId throwing_node = 8U;
    try {
        auto execution = hooks.begin_node(throwing_graph, throwing_node);
        throw std::runtime_error("expected node failure");
    }
    catch (const std::runtime_error&) {
    }

    const auto throwing_events =
        hooks.debugger().events_for(throwing_graph);
    if (throwing_events.size() != 2U ||
        throwing_events[0].kind != DebugEventKind::NodeStarted ||
        throwing_events[1].kind != DebugEventKind::NodeFailed ||
        !throwing_events[1].has_error) {
        return EXIT_FAILURE;
    }

    NodeProfile throwing_profile;
    if (!hooks.profiler().find(
            throwing_graph, throwing_node, throwing_profile) ||
        throwing_profile.calls != 1U ||
        throwing_profile.failures != 1U) {
        return EXIT_FAILURE;
    }

    return EXIT_SUCCESS;
}
