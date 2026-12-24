#pragma once
// Thin C++20 adapter for wiring BlueprintDebugger and BlueprintProfiler
// into any studio graph executor. The executor remains responsible for
// honoring a true return from before_node() by pausing dispatch.
#include "blueprint_debugger.hpp"
#include "blueprint_profiler.hpp"

#include <chrono>
#include <concepts>
#include <cstdint>
#include <exception>
#include <functional>
#include <string_view>
#include <thread>
#include <type_traits>
#include <utility>

namespace mtb::blueprint {

enum class NodeExecutionStatus : std::uint8_t {
    Executed,
    PausedAtBreak,
    NodeFailed
};

[[nodiscard]] constexpr std::string_view
node_execution_status_name(NodeExecutionStatus status) noexcept
{
    using enum NodeExecutionStatus;
    switch (status) {
        case Executed: return "Executed";
        case PausedAtBreak: return "PausedAtBreak";
        case NodeFailed: return "NodeFailed";
    }
    return "Unknown";
}

class BlueprintExecutionHooks final {
public:
    class NodeScope final {
    public:
        NodeScope(
            BlueprintExecutionHooks& owner,
            GraphId graph,
            NodeId node) noexcept
            : owner_(&owner),
              graph_(graph),
              node_(node),
              uncaught_exceptions_(std::uncaught_exceptions()),
              profiler_scope_(
                  owner.profiler_,
                  graph,
                  node,
                  failed_)
        {
            try {
                owner_->debugger_.on_node_started(
                    graph_, node_, timestamp_ns(), thread_tag());
            }
            catch (...) {
                // Instrumentation must not abort node execution.
            }
        }

        ~NodeScope() noexcept
        {
            if (std::uncaught_exceptions() > uncaught_exceptions_) {
                failed_ = true;
            }

            if (owner_ != nullptr) {
                try {
                    owner_->debugger_.on_node_finished(
                        graph_, node_, failed_,
                        timestamp_ns(), thread_tag());
                }
                catch (...) {
                    // Destruction and exception unwinding must remain noexcept.
                }
            }
        }

        NodeScope(const NodeScope&) = delete;
        NodeScope& operator=(const NodeScope&) = delete;
        NodeScope(NodeScope&&) = delete;
        NodeScope& operator=(NodeScope&&) = delete;

        void mark_failed() noexcept { failed_ = true; }
        [[nodiscard]] bool failed() const noexcept { return failed_; }

    private:
        [[nodiscard]] static std::uint64_t timestamp_ns() noexcept
        {
            const auto now = std::chrono::steady_clock::now()
                .time_since_epoch();
            return static_cast<std::uint64_t>(
                std::chrono::duration_cast<std::chrono::nanoseconds>(
                    now).count());
        }

        [[nodiscard]] static std::uint32_t thread_tag() noexcept
        {
            return static_cast<std::uint32_t>(
                std::hash<std::thread::id>{}(
                    std::this_thread::get_id()));
        }

        BlueprintExecutionHooks* owner_;
        GraphId graph_;
        NodeId node_;
        int uncaught_exceptions_ = 0;
        bool failed_ = false;
        BlueprintProfiler::Scope profiler_scope_;
    };

    explicit BlueprintExecutionHooks(
        std::size_t event_capacity =
            BlueprintDebugger::default_event_capacity,
        double ema_alpha =
            BlueprintProfiler::default_ema_alpha,
        std::size_t max_profiles =
            BlueprintProfiler::default_max_profiles)
        : debugger_(event_capacity),
          profiler_(ema_alpha, max_profiles)
    {
    }

    BlueprintExecutionHooks(const BlueprintExecutionHooks&) = delete;
    BlueprintExecutionHooks& operator=(const BlueprintExecutionHooks&) = delete;

    [[nodiscard]] bool before_node(
        GraphId graph, NodeId node)
    {
        return debugger_.should_break_before(graph, node);
    }

    [[nodiscard]] NodeScope begin_node(
        GraphId graph, NodeId node) noexcept
    {
        return NodeScope(*this, graph, node);
    }

    template<class Callable>
        requires std::invocable<Callable>
    [[nodiscard]] NodeExecutionStatus execute_node(
        GraphId graph,
        NodeId node,
        Callable&& callable)
    {
        if (before_node(graph, node)) {
            return NodeExecutionStatus::PausedAtBreak;
        }

        auto scope = begin_node(graph, node);
        try {
            if constexpr (std::same_as<
                    std::invoke_result_t<Callable>, bool>) {
                if (!std::invoke(std::forward<Callable>(callable))) {
                    scope.mark_failed();
                }
            }
            else {
                (void)std::invoke(std::forward<Callable>(callable));
            }
        }
        catch (...) {
            scope.mark_failed();
        }

        return scope.failed()
            ? NodeExecutionStatus::NodeFailed
            : NodeExecutionStatus::Executed;
    }

    void graph_tick_finished(GraphId graph)
    {
        debugger_.on_graph_tick_finished(graph);
    }

    void pause(GraphId graph, NodeId current_node = 0U)
    {
        debugger_.pause(graph, current_node);
    }

    void resume(GraphId graph)
    {
        debugger_.mark_resumed(graph);
    }

    void step_node(GraphId graph)
    {
        debugger_.step_node(graph);
    }

    void step_graph(GraphId graph)
    {
        debugger_.step_graph(graph);
    }

    void stop(GraphId graph)
    {
        debugger_.stop(graph);
    }

    [[nodiscard]] BlueprintDebugger& debugger() noexcept
    {
        return debugger_;
    }

    [[nodiscard]] const BlueprintDebugger& debugger() const noexcept
    {
        return debugger_;
    }

    [[nodiscard]] BlueprintProfiler& profiler() noexcept
    {
        return profiler_;
    }

    [[nodiscard]] const BlueprintProfiler& profiler() const noexcept
    {
        return profiler_;
    }

private:
    BlueprintDebugger debugger_;
    BlueprintProfiler profiler_;
};

} // namespace mtb::blueprint
