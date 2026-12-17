#pragma once
// Shared Core bounded Blueprint node execution queue.
// C++20, header-only, local-first.

#include "blueprint_execution_context.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <iterator>
#include <limits>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace mtb::blueprint {

enum class ExecutionPriority : std::uint8_t {
    Background = 0U,
    Low = 1U,
    Normal = 2U,
    High = 3U,
    Immediate = 4U
};

[[nodiscard]] constexpr std::string_view execution_priority_name(
    const ExecutionPriority priority) noexcept
{
    switch (priority) {
    case ExecutionPriority::Background:
        return "Background";
    case ExecutionPriority::Low:
        return "Low";
    case ExecutionPriority::Normal:
        return "Normal";
    case ExecutionPriority::High:
        return "High";
    case ExecutionPriority::Immediate:
        return "Immediate";
    }
    return "Unknown";
}

enum class QueueEnqueueStatus : std::uint8_t {
    Enqueued,
    DuplicateIgnored,
    CapacityExceeded,
    InvalidRequest,
    Closed
};

[[nodiscard]] constexpr std::string_view queue_enqueue_status_name(
    const QueueEnqueueStatus status) noexcept
{
    switch (status) {
    case QueueEnqueueStatus::Enqueued:
        return "Enqueued";
    case QueueEnqueueStatus::DuplicateIgnored:
        return "DuplicateIgnored";
    case QueueEnqueueStatus::CapacityExceeded:
        return "CapacityExceeded";
    case QueueEnqueueStatus::InvalidRequest:
        return "InvalidRequest";
    case QueueEnqueueStatus::Closed:
        return "Closed";
    }
    return "Unknown";
}

enum class QueueOverflowPolicy : std::uint8_t {
    RejectNew,
    DropLowestPriority
};

struct ExecutionQueueOptions {
    std::size_t max_capacity = 16'384U;
    std::size_t max_per_graph = 4'096U;
    std::size_t max_inputs_per_item = 64U;
    std::size_t max_type_id_bytes = 128U;
    bool deduplicate_nodes = false;
    QueueOverflowPolicy overflow_policy = QueueOverflowPolicy::RejectNew;
};

struct QueuedNodeTask {
    GraphId graph_id = 0;
    NodeId node_id = 0;
    std::string node_type_id{};
    ExecutionPriority priority = ExecutionPriority::Normal;
    std::uint32_t delay_ticks = 0;
    ExecutionSequence sequence = 0;
    NodeId source_node_id = 0;
    std::uint32_t depth = 0;
    std::vector<RuntimeValue> inputs{};
    bool allow_duplicate = false;
};

struct EnqueueResult {
    QueueEnqueueStatus status = QueueEnqueueStatus::Enqueued;
    ExecutionSequence sequence = 0;
    std::size_t queue_size = 0;

    [[nodiscard]] explicit operator bool() const noexcept
    {
        return status == QueueEnqueueStatus::Enqueued;
    }
};

struct ExecutionQueueSnapshot {
    std::size_t pending_count = 0;
    std::size_t ready_count = 0;
    std::size_t delayed_count = 0;
    std::size_t max_capacity = 0;
    std::size_t peak_size = 0;
    std::uint64_t total_enqueued = 0;
    std::uint64_t total_dequeued = 0;
    std::uint64_t total_dropped = 0;
    std::uint64_t total_deduplicated = 0;
    std::uint64_t total_evicted = 0;
    std::uint64_t total_cancelled = 0;
    bool closed = false;
};

class BlueprintExecutionQueue final {
public:
    static constexpr std::size_t kLaneCount = 5U;

    explicit BlueprintExecutionQueue(
        const ExecutionQueueOptions& options = {}) noexcept
        : options_(sanitize_options(options))
    {
    }

    BlueprintExecutionQueue(const BlueprintExecutionQueue&) = delete;
    BlueprintExecutionQueue& operator=(const BlueprintExecutionQueue&) = delete;
    BlueprintExecutionQueue(BlueprintExecutionQueue&&) = delete;
    BlueprintExecutionQueue& operator=(BlueprintExecutionQueue&&) = delete;

    [[nodiscard]] EnqueueResult enqueue(QueuedNodeTask task)
    {
        if (task.graph_id == 0U ||
            task.node_id == 0U ||
            task.node_type_id.size() > options_.max_type_id_bytes ||
            task.inputs.size() > options_.max_inputs_per_item)
        {
            std::scoped_lock lock(mutex_);
            return EnqueueResult{
                QueueEnqueueStatus::InvalidRequest,
                0U,
                total_size_
            };
        }

        const std::size_t target_lane = lane_index(task.priority);
        task.priority = static_cast<ExecutionPriority>(target_lane);

        std::scoped_lock lock(mutex_);
        if (closed_.load(std::memory_order_acquire)) {
            return EnqueueResult{
                QueueEnqueueStatus::Closed,
                0U,
                total_size_
            };
        }

        const NodeKey node_key{task.graph_id, task.node_id};
        if (options_.deduplicate_nodes && !task.allow_duplicate) {
            const auto dup_it = node_counts_.find(node_key);
            if (dup_it != node_counts_.end() && dup_it->second > 0U) {
                total_deduplicated_ = saturating_add(total_deduplicated_, 1U);
                return EnqueueResult{
                    QueueEnqueueStatus::DuplicateIgnored,
                    0U,
                    total_size_
                };
            }
        }

        const std::size_t current_graph_count = graph_count_locked(task.graph_id);
        if (current_graph_count >= options_.max_per_graph) {
            if (options_.overflow_policy !=
                    QueueOverflowPolicy::DropLowestPriority ||
                !evict_lower_priority_for_graph_locked(
                    task.graph_id, target_lane))
            {
                total_dropped_ = saturating_add(total_dropped_, 1U);
                return EnqueueResult{
                    QueueEnqueueStatus::CapacityExceeded,
                    0U,
                    total_size_
                };
            }
        }

        if (total_size_ >= options_.max_capacity) {
            if (options_.overflow_policy !=
                    QueueOverflowPolicy::DropLowestPriority ||
                !evict_lower_priority_global_locked(target_lane))
            {
                total_dropped_ = saturating_add(total_dropped_, 1U);
                return EnqueueResult{
                    QueueEnqueueStatus::CapacityExceeded,
                    0U,
                    total_size_
                };
            }
        }

        next_sequence_ = saturating_add(next_sequence_, 1U);
        task.sequence = next_sequence_;

        lanes_[target_lane].push_back(std::move(task));
        ++total_size_;
        ++node_counts_[node_key];
        ++graph_counts_[node_key.graph_id];
        if (total_size_ > peak_size_) {
            peak_size_ = total_size_;
        }
        total_enqueued_ = saturating_add(total_enqueued_, 1U);

        return EnqueueResult{
            QueueEnqueueStatus::Enqueued,
            next_sequence_,
            total_size_
        };
    }

    [[nodiscard]] EnqueueResult try_enqueue(
        const GraphId graph_id,
        const NodeId node_id,
        const ExecutionPriority priority = ExecutionPriority::Normal,
        std::vector<RuntimeValue> inputs = {},
        std::string node_type_id = {})
    {
        QueuedNodeTask task;
        task.graph_id = graph_id;
        task.node_id = node_id;
        task.node_type_id = std::move(node_type_id);
        task.priority = priority;
        task.inputs = std::move(inputs);
        return enqueue(std::move(task));
    }

    [[nodiscard]] std::vector<EnqueueResult> enqueue_batch(
        const std::span<const QueuedNodeTask> tasks)
    {
        std::vector<EnqueueResult> results;
        results.reserve(tasks.size());
        for (const auto& task : tasks) {
            results.push_back(enqueue(task));
        }
        return results;
    }

    [[nodiscard]] std::optional<QueuedNodeTask> try_dequeue(
        const std::optional<GraphId> graph_filter = std::nullopt)
    {
        if (graph_filter.has_value() && *graph_filter == 0U) {
            return std::nullopt;
        }

        std::scoped_lock lock(mutex_);
        for (std::size_t rev = 0; rev < kLaneCount; ++rev) {
            const std::size_t lane_idx = (kLaneCount - 1U) - rev;
            auto& lane = lanes_[lane_idx];
            for (auto it = lane.begin(); it != lane.end(); ++it) {
                if (it->delay_ticks != 0U) {
                    continue;
                }
                if (graph_filter.has_value() &&
                    it->graph_id != *graph_filter)
                {
                    continue;
                }

                QueuedNodeTask out = std::move(*it);
                lane.erase(it);
                decrement_accounting_locked(out.graph_id, out.node_id);
                total_dequeued_ = saturating_add(total_dequeued_, 1U);
                return out;
            }
        }
        return std::nullopt;
    }

    [[nodiscard]] std::vector<QueuedNodeTask> dequeue_batch(
        const std::size_t max_items,
        const std::optional<GraphId> graph_filter = std::nullopt)
    {
        std::vector<QueuedNodeTask> batch;
        if (max_items == 0U ||
            (graph_filter.has_value() && *graph_filter == 0U))
        {
            return batch;
        }

        std::scoped_lock lock(mutex_);
        const std::size_t reserve_count = (std::min)(max_items, total_size_);
        batch.reserve(reserve_count);

        for (std::size_t rev = 0;
             rev < kLaneCount && batch.size() < max_items;
             ++rev)
        {
            const std::size_t lane_idx = (kLaneCount - 1U) - rev;
            auto& lane = lanes_[lane_idx];
            for (auto it = lane.begin();
                 it != lane.end() && batch.size() < max_items;)
            {
                if (it->delay_ticks == 0U &&
                    (!graph_filter.has_value() ||
                     it->graph_id == *graph_filter))
                {
                    const GraphId g = it->graph_id;
                    const NodeId n = it->node_id;
                    batch.push_back(std::move(*it));
                    it = lane.erase(it);
                    decrement_accounting_locked(g, n);
                    total_dequeued_ = saturating_add(total_dequeued_, 1U);
                } else {
                    ++it;
                }
            }
        }
        return batch;
    }

    [[nodiscard]] std::optional<QueuedNodeTask> peek(
        const std::optional<GraphId> graph_filter = std::nullopt) const
    {
        if (graph_filter.has_value() && *graph_filter == 0U) {
            return std::nullopt;
        }

        std::scoped_lock lock(mutex_);
        for (std::size_t rev = 0; rev < kLaneCount; ++rev) {
            const std::size_t lane_idx = (kLaneCount - 1U) - rev;
            const auto& lane = lanes_[lane_idx];
            for (const auto& item : lane) {
                if (item.delay_ticks != 0U) {
                    continue;
                }
                if (graph_filter.has_value() &&
                    item.graph_id != *graph_filter)
                {
                    continue;
                }
                return item;
            }
        }
        return std::nullopt;
    }

    // Decrements delay_ticks on matching queued tasks; returns count that
    // transitioned from delayed (delay_ticks > 0) to ready (delay_ticks == 0).
    std::size_t advance_tick(
        const std::optional<GraphId> graph_filter = std::nullopt)
    {
        if (graph_filter.has_value() && *graph_filter == 0U) {
            return 0U;
        }

        std::size_t newly_ready = 0U;
        std::scoped_lock lock(mutex_);
        for (auto& lane : lanes_) {
            for (auto& item : lane) {
                if (graph_filter.has_value() &&
                    item.graph_id != *graph_filter)
                {
                    continue;
                }
                if (item.delay_ticks > 0U) {
                    --item.delay_ticks;
                    if (item.delay_ticks == 0U) {
                        ++newly_ready;
                    }
                }
            }
        }
        return newly_ready;
    }

    [[nodiscard]] bool contains(
        const GraphId graph_id,
        const NodeId node_id) const
    {
        if (graph_id == 0U || node_id == 0U) {
            return false;
        }
        std::scoped_lock lock(mutex_);
        const auto it = node_counts_.find(NodeKey{graph_id, node_id});
        return it != node_counts_.end() && it->second > 0U;
    }

    std::size_t cancel_graph(const GraphId graph_id)
    {
        if (graph_id == 0U) {
            return 0U;
        }

        std::size_t removed = 0U;
        std::scoped_lock lock(mutex_);
        if (graph_count_locked(graph_id) == 0U) {
            return 0U;
        }

        for (auto& lane : lanes_) {
            for (auto it = lane.begin(); it != lane.end();) {
                if (it->graph_id == graph_id) {
                    const NodeId n = it->node_id;
                    it = lane.erase(it);
                    decrement_accounting_locked(graph_id, n);
                    ++removed;
                } else {
                    ++it;
                }
            }
        }
        total_cancelled_ = saturating_add(
            total_cancelled_, static_cast<std::uint64_t>(removed));
        return removed;
    }

    std::size_t cancel_node(const GraphId graph_id, const NodeId node_id)
    {
        if (graph_id == 0U || node_id == 0U) {
            return 0U;
        }

        std::size_t removed = 0U;
        std::scoped_lock lock(mutex_);
        const auto count_it = node_counts_.find(NodeKey{graph_id, node_id});
        if (count_it == node_counts_.end() || count_it->second == 0U) {
            return 0U;
        }

        for (auto& lane : lanes_) {
            for (auto it = lane.begin(); it != lane.end();) {
                if (it->graph_id == graph_id && it->node_id == node_id) {
                    it = lane.erase(it);
                    decrement_accounting_locked(graph_id, node_id);
                    ++removed;
                } else {
                    ++it;
                }
            }
        }
        total_cancelled_ = saturating_add(
            total_cancelled_, static_cast<std::uint64_t>(removed));
        return removed;
    }

    std::size_t drain_graph(
        const GraphId graph_id,
        std::vector<QueuedNodeTask>& out_tasks)
    {
        if (graph_id == 0U) {
            return 0U;
        }

        std::size_t drained = 0U;
        std::scoped_lock lock(mutex_);
        const std::size_t graph_pending = graph_count_locked(graph_id);
        if (graph_pending == 0U) {
            return 0U;
        }
        out_tasks.reserve(out_tasks.size() + graph_pending);

        for (std::size_t rev = 0; rev < kLaneCount; ++rev) {
            const std::size_t lane_idx = (kLaneCount - 1U) - rev;
            auto& lane = lanes_[lane_idx];
            for (auto it = lane.begin(); it != lane.end();) {
                if (it->graph_id == graph_id) {
                    const NodeId n = it->node_id;
                    out_tasks.push_back(std::move(*it));
                    it = lane.erase(it);
                    decrement_accounting_locked(graph_id, n);
                    ++drained;
                } else {
                    ++it;
                }
            }
        }
        return drained;
    }

    void clear()
    {
        std::scoped_lock lock(mutex_);
        total_cancelled_ = saturating_add(
            total_cancelled_, static_cast<std::uint64_t>(total_size_));
        for (auto& lane : lanes_) {
            lane.clear();
        }
        node_counts_.clear();
        graph_counts_.clear();
        total_size_ = 0U;
    }

    void close() noexcept
    {
        std::scoped_lock lock(mutex_);
        closed_.store(true, std::memory_order_release);
    }

    void reopen() noexcept
    {
        std::scoped_lock lock(mutex_);
        closed_.store(false, std::memory_order_release);
    }

    [[nodiscard]] bool is_closed() const noexcept
    {
        return closed_.load(std::memory_order_acquire);
    }

    void reset()
    {
        std::scoped_lock lock(mutex_);
        for (auto& lane : lanes_) {
            lane.clear();
        }
        node_counts_.clear();
        graph_counts_.clear();
        total_size_ = 0U;
        peak_size_ = 0U;
        next_sequence_ = 0U;
        total_enqueued_ = 0U;
        total_dequeued_ = 0U;
        total_dropped_ = 0U;
        total_deduplicated_ = 0U;
        total_evicted_ = 0U;
        total_cancelled_ = 0U;
        closed_.store(false, std::memory_order_release);
    }

    [[nodiscard]] std::size_t size(
        const std::optional<GraphId> graph_filter = std::nullopt) const
    {
        if (graph_filter.has_value() && *graph_filter == 0U) {
            return 0U;
        }
        std::scoped_lock lock(mutex_);
        if (!graph_filter.has_value()) {
            return total_size_;
        }
        return graph_count_locked(*graph_filter);
    }

    [[nodiscard]] std::size_t ready_size(
        const std::optional<GraphId> graph_filter = std::nullopt) const
    {
        if (graph_filter.has_value() && *graph_filter == 0U) {
            return 0U;
        }
        std::size_t ready = 0U;
        std::scoped_lock lock(mutex_);
        for (const auto& lane : lanes_) {
            for (const auto& item : lane) {
                if (item.delay_ticks == 0U &&
                    (!graph_filter.has_value() ||
                     item.graph_id == *graph_filter))
                {
                    ++ready;
                }
            }
        }
        return ready;
    }

    [[nodiscard]] bool empty() const
    {
        std::scoped_lock lock(mutex_);
        return total_size_ == 0U;
    }

    [[nodiscard]] ExecutionQueueSnapshot snapshot() const
    {
        std::scoped_lock lock(mutex_);
        std::size_t ready = 0U;
        for (const auto& lane : lanes_) {
            for (const auto& item : lane) {
                if (item.delay_ticks == 0U) {
                    ++ready;
                }
            }
        }
        return ExecutionQueueSnapshot{
            total_size_,
            ready,
            total_size_ - ready,
            options_.max_capacity,
            peak_size_,
            total_enqueued_,
            total_dequeued_,
            total_dropped_,
            total_deduplicated_,
            total_evicted_,
            total_cancelled_,
            closed_.load(std::memory_order_acquire)
        };
    }

    [[nodiscard]] ExecutionQueueOptions options() const noexcept
    {
        return options_;
    }

private:
    struct NodeKey {
        GraphId graph_id = 0;
        NodeId node_id = 0;

        bool operator==(const NodeKey&) const noexcept = default;
    };

    struct NodeKeyHash {
        [[nodiscard]] std::size_t operator()(
            const NodeKey& key) const noexcept
        {
            std::uint64_t h = key.graph_id * 0x9E3779B97F4A7C15ULL;
            h ^= (key.node_id * 0xBF58476D1CE4E5B9ULL) +
                0x9E3779B97F4A7C15ULL + (h << 6U) + (h >> 2U);
            h ^= (h >> 30U);
            h *= 0xBF58476D1CE4E5B9ULL;
            h ^= (h >> 27U);
            return static_cast<std::size_t>(h);
        }
    };

    [[nodiscard]] static ExecutionQueueOptions sanitize_options(
        ExecutionQueueOptions opts) noexcept
    {
        if (opts.max_capacity == 0U) {
            opts.max_capacity = 1U;
        }
        if (opts.max_per_graph == 0U || opts.max_per_graph > opts.max_capacity) {
            opts.max_per_graph = opts.max_capacity;
        }
        if (opts.max_inputs_per_item == 0U) {
            opts.max_inputs_per_item = 64U;
        }
        if (opts.max_type_id_bytes == 0U) {
            opts.max_type_id_bytes = 128U;
        }
        return opts;
    }

    [[nodiscard]] static constexpr std::size_t lane_index(
        const ExecutionPriority priority) noexcept
    {
        const auto raw = static_cast<std::size_t>(priority);
        return raw < kLaneCount ? raw : (kLaneCount - 1U);
    }

    [[nodiscard]] static constexpr std::uint64_t saturating_add(
        const std::uint64_t a,
        const std::uint64_t b) noexcept
    {
        const std::uint64_t max_val =
            (std::numeric_limits<std::uint64_t>::max)();
        return b > (max_val - a) ? max_val : a + b;
    }

    [[nodiscard]] std::size_t graph_count_locked(
        const GraphId graph_id) const noexcept
    {
        const auto it = graph_counts_.find(graph_id);
        return it == graph_counts_.end() ? 0U : it->second;
    }

    void decrement_accounting_locked(
        const GraphId graph_id,
        const NodeId node_id) noexcept
    {
        if (total_size_ > 0U) {
            --total_size_;
        }
        const auto nit = node_counts_.find(NodeKey{graph_id, node_id});
        if (nit != node_counts_.end()) {
            if (nit->second <= 1U) {
                node_counts_.erase(nit);
            } else {
                --nit->second;
            }
        }
        const auto git = graph_counts_.find(graph_id);
        if (git != graph_counts_.end()) {
            if (git->second <= 1U) {
                graph_counts_.erase(git);
            } else {
                --git->second;
            }
        }
    }

    [[nodiscard]] bool evict_lower_priority_global_locked(
        const std::size_t incoming_lane) noexcept
    {
        for (std::size_t lane_idx = 0; lane_idx < incoming_lane; ++lane_idx) {
            auto& lane = lanes_[lane_idx];
            if (!lane.empty()) {
                const GraphId g = lane.back().graph_id;
                const NodeId n = lane.back().node_id;
                lane.pop_back();
                decrement_accounting_locked(g, n);
                total_evicted_ = saturating_add(total_evicted_, 1U);
                return true;
            }
        }
        return false;
    }

    [[nodiscard]] bool evict_lower_priority_for_graph_locked(
        const GraphId graph_id,
        const std::size_t incoming_lane) noexcept
    {
        for (std::size_t lane_idx = 0; lane_idx < incoming_lane; ++lane_idx) {
            auto& lane = lanes_[lane_idx];
            for (auto rit = lane.rbegin(); rit != lane.rend(); ++rit) {
                if (rit->graph_id == graph_id) {
                    const NodeId n = rit->node_id;
                    const auto fwd_it = std::next(rit).base();
                    lane.erase(fwd_it);
                    decrement_accounting_locked(graph_id, n);
                    total_evicted_ = saturating_add(total_evicted_, 1U);
                    return true;
                }
            }
        }
        return false;
    }

    mutable std::mutex mutex_;
    ExecutionQueueOptions options_{};
    std::array<std::deque<QueuedNodeTask>, kLaneCount> lanes_{};
    std::unordered_map<NodeKey, std::size_t, NodeKeyHash> node_counts_{};
    std::unordered_map<GraphId, std::size_t> graph_counts_{};
    std::size_t total_size_ = 0U;
    std::size_t peak_size_ = 0U;
    ExecutionSequence next_sequence_ = 0U;
    std::uint64_t total_enqueued_ = 0U;
    std::uint64_t total_dequeued_ = 0U;
    std::uint64_t total_dropped_ = 0U;
    std::uint64_t total_deduplicated_ = 0U;
    std::uint64_t total_evicted_ = 0U;
    std::uint64_t total_cancelled_ = 0U;
    std::atomic<bool> closed_{false};
};

} // namespace mtb::blueprint