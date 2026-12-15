#include "../Source/Core/blueprint_execution_hooks.hpp"

#include <atomic>
#include <cstdlib>
#include <limits>
#include <stdexcept>
#include <thread>
#include <vector>

using namespace mtb::blueprint;

static_assert(
    node_execution_status_name(NodeExecutionStatus::Executed) == "Executed");

int main()
{
    BlueprintExecutionHooks hooks;

    // Invalid graph/node handling.
    if (hooks.execute_node(0U, 1U, []() { return true; }) !=
            NodeExecutionStatus::Invalid ||
        hooks.execute_node(1U, 0U, []() { return true; }) !=
            NodeExecutionStatus::Invalid)
    {
        return EXIT_FAILURE;
    }

    // Successful node & GraphTickScope counting.
    {
        auto tick = hooks.begin_graph_tick(1U);
        const auto s1 = hooks.execute_node(
            tick, 1U, 10U, []() { return true; });
        const auto s2 = hooks.execute_node(
            tick, 1U, 11U, []() {});
        if (s1 != NodeExecutionStatus::Executed ||
            s2 != NodeExecutionStatus::Executed ||
            tick.executed_nodes() != 2U)
        {
            return EXIT_FAILURE;
        }
    }

    const auto fsum = hooks.profiler().frame_summary(1U);
    if (fsum.sample_count != 1U || fsum.total_executed_nodes != 2U) {
        return EXIT_FAILURE;
    }

    // Boolean return false marks failure.
    if (hooks.execute_node(1U, 12U, []() { return false; }) !=
        NodeExecutionStatus::Failed)
    {
        return EXIT_FAILURE;
    }

    // Exception thrown inside execute_node marks failure and stays safe.
    if (hooks.execute_node(1U, 13U, []() -> bool {
            throw std::runtime_error("node failure");
        }) != NodeExecutionStatus::Failed)
    {
        return EXIT_FAILURE;
    }

    NodeProfile p13;
    if (!hooks.profiler().find(1U, 13U, p13) ||
        p13.calls != 1U ||
        p13.failures != 1U)
    {
        return EXIT_FAILURE;
    }

    // Direct RAII NodeScope detects unwinding via std::uncaught_exceptions().
    try {
        BlueprintExecutionHooks::NodeScope scope(hooks, 1U, 14U);
        throw std::runtime_error("raii unwind");
    } catch (const std::runtime_error&) {
    }

    NodeProfile p14;
    if (!hooks.profiler().find(1U, 14U, p14) ||
        p14.calls != 1U ||
        p14.failures != 1U)
    {
        return EXIT_FAILURE;
    }

    // Breakpoint pause and resume.
    if (!hooks.debugger().add_breakpoint(2U, 20U)) {
        return EXIT_FAILURE;
    }
    bool bp_ran = false;
    if (hooks.execute_node(2U, 20U, [&]() {
            bp_ran = true;
            return true;
        }) != NodeExecutionStatus::Paused ||
        bp_ran ||
        !hooks.paused(2U))
    {
        return EXIT_FAILURE;
    }

    if (!hooks.debugger().remove_breakpoint(2U, 20U)) {
        return EXIT_FAILURE;
    }

    // Step node: runs one node then transitions back to Paused.
    hooks.step_node(2U);
    if (hooks.execute_node(2U, 20U, [&]() {
            bp_ran = true;
            return true;
        }) != NodeExecutionStatus::Executed ||
        !bp_ran ||
        !hooks.paused(2U))
    {
        return EXIT_FAILURE;
    }

    // Step graph: runs nodes in tick then pauses when tick completes.
    hooks.step_graph(2U);
    {
        auto tick2 = hooks.begin_graph_tick(2U);
        if (hooks.execute_node(tick2, 2U, 21U, []() { return true; }) !=
                NodeExecutionStatus::Executed ||
            hooks.paused(2U))
        {
            return EXIT_FAILURE;
        }
    }
    if (!hooks.paused(2U)) {
        return EXIT_FAILURE;
    }

    // Stop prevents execution.
    hooks.stop(2U);
    if (hooks.execute_node(2U, 22U, []() { return true; }) !=
        NodeExecutionStatus::Stopped)
    {
        return EXIT_FAILURE;
    }

    // Resume clears pause/stop.
    hooks.resume(2U);
    if (hooks.paused(2U) ||
        hooks.execute_node(2U, 22U, []() { return true; }) !=
            NodeExecutionStatus::Executed)
    {
        return EXIT_FAILURE;
    }

    // Saturating uint32_t executed_nodes counter overflow protection.
    {
        constexpr std::uint32_t max_u32 =
            (std::numeric_limits<std::uint32_t>::max)();
        auto sat_tick = hooks.begin_graph_tick(3U, max_u32 - 1U);
        sat_tick.increment_executed_nodes(5U);
        if (sat_tick.executed_nodes() != max_u32) {
            return EXIT_FAILURE;
        }
    }

    // Multithreaded concurrent execution safety.
    std::atomic<std::uint32_t> executed_count{0U};
    std::vector<std::thread> workers;
    workers.reserve(4U);
    for (std::uint64_t t = 0U; t < 4U; ++t) {
        workers.emplace_back([&hooks, &executed_count, t]() {
            const GraphId gid = 100U + t;
            auto tick = hooks.begin_graph_tick(gid);
            for (NodeId n = 1U; n <= 25U; ++n) {
                if (hooks.execute_node(tick, gid, n, []() { return true; }) ==
                    NodeExecutionStatus::Executed)
                {
                    executed_count.fetch_add(1U, std::memory_order_relaxed);
                }
            }
        });
    }
    for (auto& w : workers) {
        w.join();
    }
    if (executed_count.load(std::memory_order_relaxed) != 100U) {
        return EXIT_FAILURE;
    }

    return EXIT_SUCCESS;
}