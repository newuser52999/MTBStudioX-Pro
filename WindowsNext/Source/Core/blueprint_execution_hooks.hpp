#pragma once

// Blueprint node and graph execution hooks integrating debugger & profiler.
// C++20, header-only.

#include "blueprint_debugger.hpp"
#include "blueprint_profiler.hpp"

#include <chrono>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <functional>
#include <limits>
#include <memory>
#include <string_view>
#include <thread>
#include <type_traits>
#include <utility>

namespace mtb::blueprint {

enum class NodeExecutionStatus : std::uint8_t {
    Executed,
    Paused,
    Stopped,
    Failed,
    Invalid
};

[[nodiscard]] constexpr std::string_view node_execution_status_name(
    const NodeExecutionStatus status) noexcept
{
    switch (status) {
    case NodeExecutionStatus::Executed:
        return "Executed";
    case NodeExecutionStatus::Paused:
        return "Paused";
    case NodeExecutionStatus::Stopped:
        return "Stopped";
    case NodeExecutionStatus::Failed:
        return "Failed";
    case NodeExecutionStatus::Invalid:
        return "Invalid";
    }
    return "Unknown";
}

class BlueprintExecutionHooks final {
public:
    class NodeScope final {
    public:
        NodeScope(
            BlueprintExecutionHooks& owner,
            const GraphId graph,
            const NodeId node) noexcept
            : owner_(&owner),
              graph_(graph),
              node_(node),
              failed_(false),
              initial_uncaught_(std::uncaught_exceptions()),
              profiler_scope_(owner.profiler_, graph, node, failed_)
        {
            try {
                owner_->debugger_.on_node_started(
                    graph_, node_, timestamp_ns(), thread_tag());
            } catch (...) {
                // NodeScope construction must remain noexcept.
            }
        }

        ~NodeScope() noexcept
        {
            if (std::uncaught_exceptions() > initial_uncaught_) {
                failed_ = true;
            }
            if (owner_ != nullptr) {
                try {
                    owner_->debugger_.on_node_finished(
                        graph_, node_, failed_, timestamp_ns(), thread_tag());
                } catch (...) {
                    // NodeScope destruction must remain noexcept.
                }
            }
        }

        void mark_failed() noexcept
        {
            failed_ = true;
        }

        [[nodiscard]] bool failed() const noexcept
        {
            return failed_;
        }

        NodeScope(const NodeScope&) = delete;
        NodeScope& operator=(const NodeScope&) = delete;
        NodeScope(NodeScope&&) = delete;
        NodeScope& operator=(NodeScope&&) = delete;

    private:
        BlueprintExecutionHooks* owner_ = nullptr;
        GraphId graph_ = 0;
        NodeId node_ = 0;
        bool failed_ = false;
        int initial_uncaught_ = 0;
        BlueprintProfiler::Scope profiler_scope_;
    };

    class GraphTickScope final {
    public:
        GraphTickScope(
            BlueprintExecutionHooks& owner,
            const GraphId graph,
            const std::uint32_t executed_nodes = 0U) noexcept
            : owner_(&owner),
              graph_(graph),
              executed_nodes_(executed_nodes),
              frame_scope_(owner.profiler_, graph, executed_nodes)
        {
        }

        ~GraphTickScope() noexcept
        {
            frame_scope_.set_executed_nodes(executed_nodes_);
            if (owner_ != nullptr) {
                try {
                    owner_->debugger_.on_graph_finished(
                        graph_, timestamp_ns(), thread_tag());
                } catch (...) {
                    // GraphTickScope destruction must remain noexcept.
                }
            }
        }

        void increment_executed_nodes(const std::uint32_t delta = 1U) noexcept
        {
            const std::uint32_t max_val =
                (std::numeric_limits<std::uint32_t>::max)();
            executed_nodes_ = delta > (max_val - executed_nodes_)
                ? max_val
                : executed_nodes_ + delta;
            frame_scope_.set_executed_nodes(executed_nodes_);
        }

        [[nodiscard]] std::uint32_t executed_nodes() const noexcept
        {
            return executed_nodes_;
        }

        [[nodiscard]] GraphId graph_id() const noexcept
        {
            return graph_;
        }

        GraphTickScope(const GraphTickScope&) = delete;
        GraphTickScope& operator=(const GraphTickScope&) = delete;
        GraphTickScope(GraphTickScope&&) = delete;
        GraphTickScope& operator=(GraphTickScope&&) = delete;

    private:
        BlueprintExecutionHooks* owner_ = nullptr;
        GraphId graph_ = 0;
        std::uint32_t executed_nodes_ = 0;
        BlueprintProfiler::FrameScope frame_scope_;
    };

    BlueprintExecutionHooks()
        : owned_debugger_(std::make_unique<BlueprintDebugger>()),
          owned_profiler_(std::make_unique<BlueprintProfiler>()),
          debugger_(*owned_debugger_),
          profiler_(*owned_profiler_)
    {
    }

    explicit BlueprintExecutionHooks(
        const ProfilerOptions& profiler_options,
        const std::size_t max_debug_events = 256U)
        : owned_debugger_(
              std::make_unique<BlueprintDebugger>(max_debug_events)),
          owned_profiler_(
              std::make_unique<BlueprintProfiler>(profiler_options)),
          debugger_(*owned_debugger_),
          profiler_(*owned_profiler_)
    {
    }

    BlueprintExecutionHooks(
        BlueprintDebugger& debugger,
        BlueprintProfiler& profiler) noexcept
        : debugger_(debugger),
          profiler_(profiler)
    {
    }

    BlueprintExecutionHooks(const BlueprintExecutionHooks&) = delete;
    BlueprintExecutionHooks& operator=(
        const BlueprintExecutionHooks&) = delete;
    BlueprintExecutionHooks(BlueprintExecutionHooks&&) = delete;
    BlueprintExecutionHooks& operator=(BlueprintExecutionHooks&&) = delete;

    [[nodiscard]] GraphTickScope begin_graph_tick(
        const GraphId graph,
        const std::uint32_t initial_executed_nodes = 0U) noexcept
    {
        return GraphTickScope(*this, graph, initial_executed_nodes);
    }

    template <typename Callable>
        requires std::invocable<Callable>
    NodeExecutionStatus execute_node(
        const GraphId graph,
        const NodeId node,
        Callable&& fn)
    {
        if (graph == 0U || node == 0U) {
            return NodeExecutionStatus::Invalid;
        }

        const DebugSnapshot snap = debugger_.snapshot_for(graph);
        if (snap.mode == DebugRunMode::Stopped) {
            return NodeExecutionStatus::Stopped;
        }
        if (snap.mode == DebugRunMode::Paused || snap.pause_all_nodes) {
            return NodeExecutionStatus::Paused;
        }
        if (debugger_.should_break_before(graph, node)) {
            debugger_.on_node_started(
                graph, node, timestamp_ns(), thread_tag());
            return NodeExecutionStatus::Paused;
        }

        NodeScope scope(*this, graph, node);
        try {
            using ReturnType = std::invoke_result_t<Callable>;
            if constexpr (std::is_convertible_v<ReturnType, bool>) {
                if (!std::invoke(std::forward<Callable>(fn))) {
                    scope.mark_failed();
                    return NodeExecutionStatus::Failed;
                }
            } else {
                std::invoke(std::forward<Callable>(fn));
            }
        } catch (...) {
            scope.mark_failed();
            return NodeExecutionStatus::Failed;
        }
        return NodeExecutionStatus::Executed;
    }

    template <typename Callable>
        requires std::invocable<Callable>
    NodeExecutionStatus execute_node(
        GraphTickScope& tick,
        const GraphId graph,
        const NodeId node,
        Callable&& fn)
    {
        const NodeExecutionStatus status =
            execute_node(graph, node, std::forward<Callable>(fn));
        if (status == NodeExecutionStatus::Executed ||
            status == NodeExecutionStatus::Failed)
        {
            tick.increment_executed_nodes(1U);
        }
        return status;
    }

    void pause(const GraphId graph)
    {
        debugger_.pause(graph, timestamp_ns(), thread_tag());
    }

    void resume(const GraphId graph)
    {
        debugger_.mark_resumed(graph, timestamp_ns(), thread_tag());
    }

    void step_node(const GraphId graph)
    {
        debugger_.step_node(graph, timestamp_ns(), thread_tag());
    }

    void step_graph(const GraphId graph)
    {
        debugger_.step_graph(graph, timestamp_ns(), thread_tag());
    }

    void stop(const GraphId graph)
    {
        debugger_.stop(graph, timestamp_ns(), thread_tag());
    }

    [[nodiscard]] bool paused(const GraphId graph) const
    {
        const DebugSnapshot snap = debugger_.snapshot_for(graph);
        return snap.mode == DebugRunMode::Paused || snap.pause_all_nodes;
    }

    [[nodiscard]] DebugSnapshot debug_snapshot(const GraphId graph) const
    {
        return debugger_.snapshot_for(graph);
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

    [[nodiscard]] static std::uint64_t timestamp_ns() noexcept
    {
        const auto now =
            std::chrono::steady_clock::now().time_since_epoch();
        const auto ns =
            std::chrono::duration_cast<std::chrono::nanoseconds>(now).count();
        return ns > 0 ? static_cast<std::uint64_t>(ns) : 0U;
    }

    [[nodiscard]] static std::uint64_t thread_tag() noexcept
    {
        std::uint64_t x = static_cast<std::uint64_t>(
            std::hash<std::thread::id>{}(std::this_thread::get_id()));
        x += 0x9E3779B97F4A7C15ULL;
        x = (x ^ (x >> 30U)) * 0xBF58476D1CE4E5B9ULL;
        x = (x ^ (x >> 27U)) * 0x94D049BB133111EBULL;
        x = x ^ (x >> 31U);
        return x;
    }

private:
    std::unique_ptr<BlueprintDebugger> owned_debugger_;
    std::unique_ptr<BlueprintProfiler> owned_profiler_;
    BlueprintDebugger& debugger_;
    BlueprintProfiler& profiler_;
};

} // namespace mtb::blueprint