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


    // execute_node: successful bool and void callbacks are executed once.
    constexpr GraphId adapter_graph = 44U;
    constexpr NodeId adapter_node = 9U;
    int invocation_count = 0;
    const auto success = hooks.execute_node(
        adapter_graph, adapter_node, [&]() -> bool {
            ++invocation_count;
            return true;
        });
    if (success != NodeExecutionStatus::Executed ||
        invocation_count != 1) {
        return EXIT_FAILURE;
    }

    const auto void_success = hooks.execute_node(
        adapter_graph, 10U, [&]() {
            ++invocation_count;
        });
    if (void_success != NodeExecutionStatus::Executed ||
        invocation_count != 2) {
        return EXIT_FAILURE;
    }

    // A false result is a node failure and still produces one profile.
    const auto false_result = hooks.execute_node(
        adapter_graph, 11U, []() -> bool { return false; });
    if (false_result != NodeExecutionStatus::NodeFailed) {
        return EXIT_FAILURE;
    }

    // Exceptions are contained at the node boundary and reported as failure.
    const auto exception_result = hooks.execute_node(
        adapter_graph, 12U, []() {
            throw std::runtime_error("expected callback failure");
        });
    if (exception_result != NodeExecutionStatus::NodeFailed) {
        return EXIT_FAILURE;
    }

    // A breakpoint prevents callback invocation and reports the pause.
    constexpr NodeId breakpoint_node = 13U;
    if (!hooks.debugger().add_breakpoint(adapter_graph, breakpoint_node)) {
        return EXIT_FAILURE;
    }
    bool breakpoint_callback_ran = false;
    const auto paused = hooks.execute_node(
        adapter_graph, breakpoint_node, [&]() {
            breakpoint_callback_ran = true;
        });
    if (paused != NodeExecutionStatus::PausedAtBreak ||
        breakpoint_callback_ran) {
        return EXIT_FAILURE;
    }
    hooks.resume(adapter_graph);

    // Failed and successful executions must be represented in profiler data.
    NodeProfile adapter_profile;
    if (!hooks.profiler().find(adapter_graph, 11U, adapter_profile) ||
        adapter_profile.calls != 1U ||
        adapter_profile.failures != 1U ||
        !hooks.profiler().find(adapter_graph, 12U, adapter_profile) ||
        adapter_profile.calls != 1U ||
        adapter_profile.failures != 1U ||
        !hooks.profiler().find(adapter_graph, adapter_node, adapter_profile) ||
        adapter_profile.calls != 1U ||
        adapter_profile.failures != 0U) {
        return EXIT_FAILURE;
    }

    return EXIT_SUCCESS;
}
