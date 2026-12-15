#pragma once

// Shared Core node-level Blueprint profiler. C++20, header-only.

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <iomanip>
#include <limits>
#include <locale>
#include <mutex>
#include <optional>
#include <ostream>
#include <ranges>
#include <span>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace mtb::blueprint {

using GraphId = std::uint64_t;
using NodeId = std::uint64_t;

static_assert(
    std::unsigned_integral<GraphId> &&
    std::unsigned_integral<NodeId>);

struct NodeTimingSample {
    GraphId graph_id = 0;
    NodeId node_id = 0;
    double elapsed_ms = 0.0;
    bool failed = false;
};

struct NodeProfile {
    GraphId graph_id = 0;
    NodeId node_id = 0;
    std::uint64_t calls = 0;
    std::uint64_t failures = 0;
    double total_ms = 0.0;
    double min_ms = 0.0;
    double max_ms = 0.0;
    double mean_ms = 0.0;
    double ema_ms = 0.0;
    double last_ms = 0.0;

    [[nodiscard]] double average_ms() const noexcept
    {
        return calls != 0U
            ? total_ms / static_cast<double>(calls)
            : 0.0;
    }

    [[nodiscard]] double failure_rate_percent() const noexcept
    {
        return calls != 0U
            ? 100.0 * static_cast<double>(failures) /
                static_cast<double>(calls)
            : 0.0;
    }
};

enum class NodeSortBy : std::uint8_t {
    TotalTimeDescending,
    AverageTimeDescending,
    MaxTimeDescending,
    CallsDescending,
    FailureRateDescending,
    NodeIdAscending
};

[[nodiscard]] constexpr std::string_view node_sort_by_name(
    const NodeSortBy sort_by) noexcept
{
    switch (sort_by) {
    case NodeSortBy::TotalTimeDescending:
        return "TotalTimeDescending";
    case NodeSortBy::AverageTimeDescending:
        return "AverageTimeDescending";
    case NodeSortBy::MaxTimeDescending:
        return "MaxTimeDescending";
    case NodeSortBy::CallsDescending:
        return "CallsDescending";
    case NodeSortBy::FailureRateDescending:
        return "FailureRateDescending";
    case NodeSortBy::NodeIdAscending:
        return "NodeIdAscending";
    }
    return "Unknown";
}

struct ProfilerOptions {
    double ema_alpha = 0.25;
    std::size_t max_profiles = 4096U;
    std::size_t max_node_history = 4096U;
    std::size_t max_frame_history = 1024U;
    std::size_t max_resource_history = 512U;
    std::uint32_t sample_stride = 1U;
    bool enabled = true;
};

struct ProfilerSummary {
    std::size_t node_count = 0;
    std::uint64_t total_calls = 0;
    std::uint64_t total_failures = 0;
    double total_time_ms = 0.0;
    NodeProfile slowest_node{};
};

struct GraphProfilerSummary {
    GraphId graph_id = 0;
    std::size_t node_count = 0;
    std::uint64_t total_calls = 0;
    std::uint64_t total_failures = 0;
    double total_time_ms = 0.0;
    NodeProfile slowest_node{};
};

struct NodeExecutionHistoryEntry {
    std::uint64_t sequence = 0;
    std::uint64_t timestamp_ns = 0;
    GraphId graph_id = 0;
    NodeId node_id = 0;
    double elapsed_ms = 0.0;
    bool failed = false;
};

struct FrameTimingSample {
    std::uint64_t frame_index = 0;
    std::uint64_t timestamp_ns = 0;
    GraphId graph_id = 0;
    double frame_ms = 0.0;
    double graph_eval_ms = 0.0;
    std::uint32_t executed_nodes = 0;
};

struct FrameTimingSummary {
    std::size_t sample_count = 0;
    double total_frame_ms = 0.0;
    double mean_frame_ms = 0.0;
    double min_frame_ms = 0.0;
    double max_frame_ms = 0.0;
    double p95_frame_ms = 0.0;
    double p99_frame_ms = 0.0;
    double average_fps = 0.0;
    std::uint64_t total_executed_nodes = 0;
};

struct ResourceUsageSample {
    std::uint64_t timestamp_ns = 0;
    double cpu_utilization_percent = 0.0;
    std::uint64_t process_memory_bytes = 0;
    std::uint64_t working_set_bytes = 0;
    std::uint64_t blueprint_memory_bytes = 0;
    std::uint32_t active_threads = 0;
};

struct ProfilerDiagnosticsSnapshot {
    ProfilerSummary overall_summary{};
    ProfilerSummary graph_summary{};
    std::vector<NodeProfile> slowest_nodes{};
    FrameTimingSummary frame_summary{};
    std::size_t frame_history_count = 0;
    std::size_t resource_history_count = 0;
    std::optional<ResourceUsageSample> latest_resource{};
    std::size_t estimated_memory_bytes = 0;
    std::size_t dropped_samples = 0;
    bool enabled = true;
};

class BlueprintProfiler final {
public:
    class Scope final {
    public:
        Scope(
            BlueprintProfiler& profiler,
            const GraphId graph,
            const NodeId node,
            bool& failed) noexcept
            : profiler_(&profiler),
              graph_(graph),
              node_(node),
              failed_(&failed),
              active_(
                  graph != 0U &&
                  node != 0U &&
                  profiler.should_sample_scope()),
              start_(active_ ? Clock::now() : Clock::time_point{})
        {
        }

        Scope(
            BlueprintProfiler& profiler,
            const GraphId graph,
            const NodeId node) noexcept
            : profiler_(&profiler),
              graph_(graph),
              node_(node),
              failed_(nullptr),
              active_(
                  graph != 0U &&
                  node != 0U &&
                  profiler.should_sample_scope()),
              start_(active_ ? Clock::now() : Clock::time_point{})
        {
        }

        ~Scope() noexcept
        {
            if (!active_ || profiler_ == nullptr) {
                return;
            }
            try {
                const auto end = Clock::now();
                const double elapsed_ms =
                    std::chrono::duration<double, std::milli>(end - start_)
                        .count();
                const bool is_failed = failed_ != nullptr && *failed_;
                (void)profiler_->record(graph_, node_, elapsed_ms, is_failed);
            } catch (...) {
                // Scoped timing cleanup must remain noexcept.
            }
        }

        Scope(const Scope&) = delete;
        Scope& operator=(const Scope&) = delete;
        Scope(Scope&&) = delete;
        Scope& operator=(Scope&&) = delete;

    private:
        using Clock = std::chrono::steady_clock;

        BlueprintProfiler* profiler_ = nullptr;
        GraphId graph_ = 0;
        NodeId node_ = 0;
        bool* failed_ = nullptr;
        bool active_ = false;
        Clock::time_point start_{};
    };

    class FrameScope final {
    public:
        FrameScope(
            BlueprintProfiler& profiler,
            const GraphId graph = 0U,
            const std::uint32_t executed_nodes = 0U) noexcept
            : profiler_(&profiler),
              graph_(graph),
              executed_nodes_(executed_nodes),
              active_(profiler.enabled()),
              start_(active_ ? Clock::now() : Clock::time_point{})
        {
        }

        ~FrameScope() noexcept
        {
            if (!active_ || profiler_ == nullptr) {
                return;
            }
            try {
                const auto end = Clock::now();
                const double frame_ms =
                    std::chrono::duration<double, std::milli>(end - start_)
                        .count();
                (void)profiler_->record_frame_time(
                    frame_ms,
                    frame_ms,
                    graph_,
                    executed_nodes_);
            } catch (...) {
                // Scoped frame timing cleanup must remain noexcept.
            }
        }

        void set_executed_nodes(const std::uint32_t count) noexcept
        {
            executed_nodes_ = count;
        }

        void add_executed_nodes(const std::uint32_t delta) noexcept
        {
            const std::uint32_t max_val =
                (std::numeric_limits<std::uint32_t>::max)();
            executed_nodes_ = delta > (max_val - executed_nodes_)
                ? max_val
                : executed_nodes_ + delta;
        }

        FrameScope(const FrameScope&) = delete;
        FrameScope& operator=(const FrameScope&) = delete;
        FrameScope(FrameScope&&) = delete;
        FrameScope& operator=(FrameScope&&) = delete;

    private:
        using Clock = std::chrono::steady_clock;

        BlueprintProfiler* profiler_ = nullptr;
        GraphId graph_ = 0;
        std::uint32_t executed_nodes_ = 0;
        bool active_ = false;
        Clock::time_point start_{};
    };

    explicit BlueprintProfiler(const double ema_alpha = 0.25) noexcept
        : options_(sanitize_options(ProfilerOptions{ema_alpha}))
    {
        enabled_.store(options_.enabled, std::memory_order_relaxed);
        sample_stride_.store(
            options_.sample_stride,
            std::memory_order_relaxed);
    }

    explicit BlueprintProfiler(const ProfilerOptions& options) noexcept
        : options_(sanitize_options(options))
    {
        enabled_.store(options_.enabled, std::memory_order_relaxed);
        sample_stride_.store(
            options_.sample_stride,
            std::memory_order_relaxed);
    }

    void configure(const ProfilerOptions& options)
    {
        const ProfilerOptions clean = sanitize_options(options);
        {
            std::scoped_lock lock(mutex_);
            options_ = clean;
            trim_locked();
        }
        enabled_.store(clean.enabled, std::memory_order_relaxed);
        sample_stride_.store(clean.sample_stride, std::memory_order_relaxed);
    }

    void set_enabled(const bool enabled) noexcept
    {
        enabled_.store(enabled, std::memory_order_relaxed);
    }

    [[nodiscard]] bool enabled() const noexcept
    {
        return enabled_.load(std::memory_order_relaxed);
    }

    void set_sample_stride(const std::uint32_t stride) noexcept
    {
        const std::uint32_t clean = stride == 0U ? 1U : stride;
        sample_stride_.store(clean, std::memory_order_relaxed);
    }

    [[nodiscard]] std::uint32_t sample_stride() const noexcept
    {
        return sample_stride_.load(std::memory_order_relaxed);
    }

    [[nodiscard]] Scope measure(
        const GraphId graph,
        const NodeId node,
        bool& failed) noexcept
    {
        return Scope(*this, graph, node, failed);
    }

    [[nodiscard]] Scope measure(
        const GraphId graph,
        const NodeId node) noexcept
    {
        return Scope(*this, graph, node);
    }

    [[nodiscard]] FrameScope measure_frame(
        const GraphId graph = 0U,
        const std::uint32_t executed_nodes = 0U) noexcept
    {
        return FrameScope(*this, graph, executed_nodes);
    }

    bool record(
        const GraphId graph,
        const NodeId node,
        const double elapsed_ms,
        const bool failed = false)
    {
        if (!enabled()) {
            return false;
        }
        if (graph == 0U ||
            node == 0U ||
            !std::isfinite(elapsed_ms) ||
            elapsed_ms < 0.0)
        {
            return false;
        }

        std::scoped_lock lock(mutex_);
        return record_locked(NodeTimingSample{
            graph,
            node,
            elapsed_ms,
            failed
        });
    }

    std::size_t record_batch(const std::span<const NodeTimingSample> samples)
    {
        if (!enabled() || samples.empty()) {
            return 0U;
        }

        std::scoped_lock lock(mutex_);
        std::size_t recorded = 0U;
        for (const auto& sample : samples) {
            if (sample.graph_id == 0U ||
                sample.node_id == 0U ||
                !std::isfinite(sample.elapsed_ms) ||
                sample.elapsed_ms < 0.0)
            {
                continue;
            }
            if (record_locked(sample)) {
                ++recorded;
            }
        }
        return recorded;
    }

    bool record_frame_time(
        const double frame_ms,
        const double graph_eval_ms = 0.0,
        const GraphId graph_id = 0U,
        const std::uint32_t executed_nodes = 0U,
        const std::uint64_t timestamp_ns = 0U)
    {
        if (!enabled()) {
            return false;
        }
        if (!std::isfinite(frame_ms) ||
            frame_ms < 0.0 ||
            !std::isfinite(graph_eval_ms) ||
            graph_eval_ms < 0.0)
        {
            return false;
        }

        std::scoped_lock lock(mutex_);
        if (options_.max_frame_history == 0U) {
            return false;
        }

        const std::uint64_t next_idx = saturating_add(frame_counter_, 1U);
        const std::uint64_t ts =
            timestamp_ns != 0U ? timestamp_ns : steady_now_ns();
        frame_history_.push_back(FrameTimingSample{
            next_idx,
            ts,
            graph_id,
            frame_ms,
            graph_eval_ms,
            executed_nodes
        });
        frame_counter_ = next_idx;

        while (frame_history_.size() > options_.max_frame_history) {
            frame_history_.pop_front();
        }
        return true;
    }

    bool record_resource_usage(const ResourceUsageSample& sample)
    {
        if (!enabled()) {
            return false;
        }
        if (!std::isfinite(sample.cpu_utilization_percent) ||
            sample.cpu_utilization_percent < 0.0 ||
            sample.cpu_utilization_percent > 100.0)
        {
            return false;
        }

        std::scoped_lock lock(mutex_);
        if (options_.max_resource_history == 0U) {
            return false;
        }

        ResourceUsageSample stored = sample;
        if (stored.timestamp_ns == 0U) {
            stored.timestamp_ns = steady_now_ns();
        }
        resource_history_.push_back(stored);
        while (resource_history_.size() > options_.max_resource_history) {
            resource_history_.pop_front();
        }
        return true;
    }

    [[nodiscard]] bool find(
        const GraphId graph,
        const NodeId node,
        NodeProfile& out) const
    {
        if (graph == 0U || node == 0U) {
            return false;
        }
        std::scoped_lock lock(mutex_);
        const auto it = profiles_.find(ProfileKey{graph, node});
        if (it == profiles_.end()) {
            return false;
        }
        out = it->second;
        return true;
    }

    [[nodiscard]] std::vector<NodeProfile> snapshot(
        const GraphId graph = 0U,
        const NodeSortBy sort_by = NodeSortBy::TotalTimeDescending,
        const std::size_t limit = 0U) const
    {
        std::vector<NodeProfile> result;
        {
            std::scoped_lock lock(mutex_);
            result.reserve(profiles_.size());
            for (const auto& [key, profile] : profiles_) {
                if (graph == 0U || key.graph == graph) {
                    result.push_back(profile);
                }
            }
        }
        sort_profiles(result, sort_by);
        if (limit != 0U && result.size() > limit) {
            result.resize(limit);
        }
        return result;
    }

    [[nodiscard]] std::vector<NodeProfile> slowest_nodes(
        const GraphId graph = 0U,
        const std::size_t limit = 10U) const
    {
        return snapshot(graph, NodeSortBy::TotalTimeDescending, limit);
    }

    [[nodiscard]] ProfilerSummary summary(const GraphId graph = 0U) const
    {
        std::scoped_lock lock(mutex_);
        return summarize_locked(graph);
    }

    [[nodiscard]] std::vector<GraphProfilerSummary> graph_summaries() const
    {
        std::unordered_map<GraphId, GraphProfilerSummary> grouped;
        {
            std::scoped_lock lock(mutex_);
            for (const auto& [key, profile] : profiles_) {
                auto& entry = grouped[key.graph];
                entry.graph_id = key.graph;
                ++entry.node_count;
                entry.total_calls =
                    saturating_add(entry.total_calls, profile.calls);
                entry.total_failures =
                    saturating_add(entry.total_failures, profile.failures);
                entry.total_time_ms =
                    saturating_add_double(entry.total_time_ms, profile.total_ms);
                if (entry.slowest_node.node_id == 0U ||
                    profile.total_ms > entry.slowest_node.total_ms)
                {
                    entry.slowest_node = profile;
                }
            }
        }

        std::vector<GraphProfilerSummary> result;
        result.reserve(grouped.size());
        for (const auto& [graph_id, entry] : grouped) {
            (void)graph_id;
            result.push_back(entry);
        }
        std::ranges::sort(
            result,
            [](const GraphProfilerSummary& a, const GraphProfilerSummary& b) {
                if (a.total_time_ms != b.total_time_ms) {
                    return a.total_time_ms > b.total_time_ms;
                }
                return a.graph_id < b.graph_id;
            });
        return result;
    }

    [[nodiscard]] std::vector<NodeExecutionHistoryEntry> node_history(
        const GraphId graph = 0U,
        const std::size_t limit = 0U) const
    {
        std::scoped_lock lock(mutex_);
        std::vector<NodeExecutionHistoryEntry> result;
        for (const auto& entry : node_history_) {
            if (graph == 0U || entry.graph_id == graph) {
                result.push_back(entry);
            }
        }
        if (limit != 0U && result.size() > limit) {
            const std::size_t skip = result.size() - limit;
            result.erase(
                result.begin(),
                result.begin() + static_cast<std::ptrdiff_t>(skip));
        }
        return result;
    }

    [[nodiscard]] std::vector<FrameTimingSample> frame_history(
        const GraphId graph = 0U,
        const std::size_t limit = 0U) const
    {
        std::scoped_lock lock(mutex_);
        std::vector<FrameTimingSample> result;
        for (const auto& entry : frame_history_) {
            if (graph == 0U || entry.graph_id == graph) {
                result.push_back(entry);
            }
        }
        if (limit != 0U && result.size() > limit) {
            const std::size_t skip = result.size() - limit;
            result.erase(
                result.begin(),
                result.begin() + static_cast<std::ptrdiff_t>(skip));
        }
        return result;
    }

    [[nodiscard]] FrameTimingSummary frame_summary(
        const GraphId graph = 0U) const
    {
        std::vector<double> durations;
        std::uint64_t total_nodes = 0U;
        double total_ms = 0.0;
        double min_ms = 0.0;
        double max_ms = 0.0;

        {
            std::scoped_lock lock(mutex_);
            durations.reserve(frame_history_.size());
            for (const auto& sample : frame_history_) {
                if (graph != 0U && sample.graph_id != graph) {
                    continue;
                }
                if (durations.empty()) {
                    min_ms = sample.frame_ms;
                    max_ms = sample.frame_ms;
                } else {
                    min_ms = (std::min)(min_ms, sample.frame_ms);
                    max_ms = (std::max)(max_ms, sample.frame_ms);
                }
                total_ms = saturating_add_double(total_ms, sample.frame_ms);
                total_nodes = saturating_add(
                    total_nodes,
                    static_cast<std::uint64_t>(sample.executed_nodes));
                durations.push_back(sample.frame_ms);
            }
        }

        FrameTimingSummary result;
        result.sample_count = durations.size();
        result.total_frame_ms = total_ms;
        result.total_executed_nodes = total_nodes;
        if (durations.empty()) {
            return result;
        }

        result.min_frame_ms = min_ms;
        result.max_frame_ms = max_ms;
        result.mean_frame_ms =
            total_ms / static_cast<double>(durations.size());
        result.average_fps = result.mean_frame_ms > 0.0
            ? 1000.0 / result.mean_frame_ms
            : 0.0;

        std::ranges::sort(durations);
        result.p95_frame_ms = nearest_rank_percentile(durations, 0.95);
        result.p99_frame_ms = nearest_rank_percentile(durations, 0.99);
        return result;
    }

    [[nodiscard]] std::optional<ResourceUsageSample>
    latest_resource_usage() const
    {
        std::scoped_lock lock(mutex_);
        if (resource_history_.empty()) {
            return std::nullopt;
        }
        return resource_history_.back();
    }

    [[nodiscard]] std::vector<ResourceUsageSample> resource_history(
        const std::size_t limit = 0U) const
    {
        std::scoped_lock lock(mutex_);
        std::vector<ResourceUsageSample> result(
            resource_history_.begin(),
            resource_history_.end());
        if (limit != 0U && result.size() > limit) {
            const std::size_t skip = result.size() - limit;
            result.erase(
                result.begin(),
                result.begin() + static_cast<std::ptrdiff_t>(skip));
        }
        return result;
    }

    [[nodiscard]] ProfilerDiagnosticsSnapshot diagnostics_snapshot(
        const GraphId graph = 0U,
        const std::size_t top_n = 10U) const
    {
        ProfilerDiagnosticsSnapshot snap;
        snap.enabled = enabled();

        std::vector<NodeProfile> filtered;
        {
            std::scoped_lock lock(mutex_);
            snap.overall_summary = summarize_locked(0U);
            snap.graph_summary = graph == 0U
                ? snap.overall_summary
                : summarize_locked(graph);
            snap.frame_history_count = frame_history_.size();
            snap.resource_history_count = resource_history_.size();
            if (!resource_history_.empty()) {
                snap.latest_resource = resource_history_.back();
            }
            snap.dropped_samples = dropped_samples_;
            snap.estimated_memory_bytes =
                sizeof(BlueprintProfiler) +
                profiles_.size() * (sizeof(ProfileKey) + sizeof(NodeProfile) +
                    sizeof(void*)) +
                node_history_.size() * sizeof(NodeExecutionHistoryEntry) +
                frame_history_.size() * sizeof(FrameTimingSample) +
                resource_history_.size() * sizeof(ResourceUsageSample);

            filtered.reserve(profiles_.size());
            for (const auto& [key, profile] : profiles_) {
                if (graph == 0U || key.graph == graph) {
                    filtered.push_back(profile);
                }
            }
        }

        sort_profiles(filtered, NodeSortBy::TotalTimeDescending);
        if (top_n != 0U && filtered.size() > top_n) {
            filtered.resize(top_n);
        }
        snap.slowest_nodes = std::move(filtered);
        snap.frame_summary = frame_summary(graph);
        return snap;
    }

    [[nodiscard]] std::size_t dropped_samples() const noexcept
    {
        std::scoped_lock lock(mutex_);
        return dropped_samples_;
    }

    void reset(const GraphId graph = 0U)
    {
        std::scoped_lock lock(mutex_);
        if (graph == 0U) {
            profiles_.clear();
            node_history_.clear();
            frame_history_.clear();
            resource_history_.clear();
            dropped_samples_ = 0U;
            node_history_counter_ = 0U;
            frame_counter_ = 0U;
            return;
        }

        for (auto it = profiles_.begin(); it != profiles_.end();) {
            if (it->first.graph == graph) {
                it = profiles_.erase(it);
            } else {
                ++it;
            }
        }
        std::erase_if(
            node_history_,
            [graph](const NodeExecutionHistoryEntry& e) {
                return e.graph_id == graph;
            });
        std::erase_if(
            frame_history_,
            [graph](const FrameTimingSample& e) {
                return e.graph_id == graph;
            });
    }

    bool export_csv(std::ostream& out, const GraphId graph = 0U) const
    {
        if (!out) {
            return false;
        }
        const auto rows = snapshot(graph, NodeSortBy::TotalTimeDescending);
        StreamStateGuard guard(out);
        out.imbue(std::locale::classic());
        out << std::fixed << std::setprecision(4);
        out << "graph_id,node_id,calls,failures,total_ms,min_ms,"
               "max_ms,mean_ms,ema_ms,last_ms,failure_rate_percent\n";
        for (const auto& p : rows) {
            out << p.graph_id << ','
                << p.node_id << ','
                << p.calls << ','
                << p.failures << ','
                << p.total_ms << ','
                << p.min_ms << ','
                << p.max_ms << ','
                << p.mean_ms << ','
                << p.ema_ms << ','
                << p.last_ms << ','
                << p.failure_rate_percent() << '\n';
        }
        return static_cast<bool>(out);
    }

    bool export_frame_csv(std::ostream& out, const GraphId graph = 0U) const
    {
        if (!out) {
            return false;
        }
        const auto frames = frame_history(graph);
        StreamStateGuard guard(out);
        out.imbue(std::locale::classic());
        out << std::fixed << std::setprecision(4);
        out << "frame_index,timestamp_ns,graph_id,frame_ms,"
               "graph_eval_ms,executed_nodes\n";
        for (const auto& f : frames) {
            out << f.frame_index << ','
                << f.timestamp_ns << ','
                << f.graph_id << ','
                << f.frame_ms << ','
                << f.graph_eval_ms << ','
                << f.executed_nodes << '\n';
        }
        return static_cast<bool>(out);
    }

    bool export_json(
        std::ostream& out,
        const GraphId graph = 0U,
        const std::size_t history_limit = 64U) const
    {
        if (!out) {
            return false;
        }
        const auto diag = diagnostics_snapshot(graph, history_limit);
        const auto frames = frame_history(graph, history_limit);
        const auto nodes_hist = node_history(graph, history_limit);

        StreamStateGuard guard(out);
        out.imbue(std::locale::classic());
        out << std::fixed << std::setprecision(4);

        out << "{\n";
        out << "  \"enabled\": " << (diag.enabled ? "true" : "false") << ",\n";
        out << "  \"dropped_samples\": " << diag.dropped_samples << ",\n";
        out << "  \"estimated_memory_bytes\": "
            << diag.estimated_memory_bytes << ",\n";

        out << "  \"summary\": {\n";
        out << "    \"node_count\": " << diag.graph_summary.node_count << ",\n";
        out << "    \"total_calls\": " << diag.graph_summary.total_calls << ",\n";
        out << "    \"total_failures\": "
            << diag.graph_summary.total_failures << ",\n";
        out << "    \"total_time_ms\": "
            << diag.graph_summary.total_time_ms << "\n";
        out << "  },\n";

        out << "  \"frame_summary\": {\n";
        out << "    \"sample_count\": " << diag.frame_summary.sample_count << ",\n";
        out << "    \"mean_frame_ms\": " << diag.frame_summary.mean_frame_ms << ",\n";
        out << "    \"p95_frame_ms\": " << diag.frame_summary.p95_frame_ms << ",\n";
        out << "    \"p99_frame_ms\": " << diag.frame_summary.p99_frame_ms << ",\n";
        out << "    \"average_fps\": " << diag.frame_summary.average_fps << "\n";
        out << "  },\n";

        out << "  \"frame_history\": [";
        for (std::size_t i = 0; i < frames.size(); ++i) {
            if (i != 0U) {
                out << ',';
            }
            const auto& f = frames[i];
            out << "\n    {\"frame_index\": " << f.frame_index
                << ", \"timestamp_ns\": " << f.timestamp_ns
                << ", \"graph_id\": " << f.graph_id
                << ", \"frame_ms\": " << f.frame_ms
                << ", \"graph_eval_ms\": " << f.graph_eval_ms
                << ", \"executed_nodes\": " << f.executed_nodes << "}";
        }
        out << (frames.empty() ? "],\n" : "\n  ],\n");

        out << "  \"node_history\": [";
        for (std::size_t i = 0; i < nodes_hist.size(); ++i) {
            if (i != 0U) {
                out << ',';
            }
            const auto& n = nodes_hist[i];
            out << "\n    {\"sequence\": " << n.sequence
                << ", \"timestamp_ns\": " << n.timestamp_ns
                << ", \"graph_id\": " << n.graph_id
                << ", \"node_id\": " << n.node_id
                << ", \"elapsed_ms\": " << n.elapsed_ms
                << ", \"failed\": " << (n.failed ? "true" : "false") << "}";
        }
        out << (nodes_hist.empty() ? "],\n" : "\n  ],\n");

        out << "  \"slowest_nodes\": [";
        for (std::size_t i = 0; i < diag.slowest_nodes.size(); ++i) {
            if (i != 0U) {
                out << ',';
            }
            const auto& p = diag.slowest_nodes[i];
            out << "\n    {\"graph_id\": " << p.graph_id
                << ", \"node_id\": " << p.node_id
                << ", \"calls\": " << p.calls
                << ", \"failures\": " << p.failures
                << ", \"total_ms\": " << p.total_ms
                << ", \"ema_ms\": " << p.ema_ms << "}";
        }
        out << (diag.slowest_nodes.empty() ? "]\n" : "\n  ]\n");
        out << "}\n";

        return static_cast<bool>(out);
    }

private:
    struct ProfileKey {
        GraphId graph = 0;
        NodeId node = 0;
        bool operator==(const ProfileKey&) const noexcept = default;
    };

    struct ProfileKeyHash {
        [[nodiscard]] std::size_t operator()(
            const ProfileKey& key) const noexcept
        {
            const std::uint64_t h1 = key.graph * 0x9E3779B97F4A7C15ULL;
            const std::uint64_t h2 = key.node * 0xBF58476D1CE4E5B9ULL;
            std::uint64_t mixed = h1 ^ (h2 + 0x9E3779B97F4A7C15ULL +
                (h1 << 6U) + (h1 >> 2U));
            mixed ^= (mixed >> 30U);
            mixed *= 0xBF58476D1CE4E5B9ULL;
            mixed ^= (mixed >> 27U);
            return static_cast<std::size_t>(mixed);
        }
    };

    class StreamStateGuard final {
    public:
        explicit StreamStateGuard(std::ostream& out)
            : out_(out),
              flags_(out.flags()),
              precision_(out.precision()),
              locale_(out.getloc())
        {
        }

        ~StreamStateGuard()
        {
            out_.flags(flags_);
            out_.precision(precision_);
            out_.imbue(locale_);
        }

        StreamStateGuard(const StreamStateGuard&) = delete;
        StreamStateGuard& operator=(const StreamStateGuard&) = delete;

    private:
        std::ostream& out_;
        std::ios_base::fmtflags flags_;
        std::streamsize precision_;
        std::locale locale_;
    };

    [[nodiscard]] static ProfilerOptions sanitize_options(
        ProfilerOptions options) noexcept
    {
        if (!std::isfinite(options.ema_alpha) ||
            options.ema_alpha <= 0.0 ||
            options.ema_alpha > 1.0)
        {
            options.ema_alpha = 0.25;
        }
        if (options.sample_stride == 0U) {
            options.sample_stride = 1U;
        }
        return options;
    }

    [[nodiscard]] static constexpr std::uint64_t saturating_add(
        const std::uint64_t a,
        const std::uint64_t b) noexcept
    {
        const std::uint64_t max_val =
            (std::numeric_limits<std::uint64_t>::max)();
        return b > (max_val - a) ? max_val : a + b;
    }

    [[nodiscard]] static double saturating_add_double(
        const double a,
        const double b) noexcept
    {
        const double combined = a + b;
        return std::isfinite(combined)
            ? combined
            : (std::numeric_limits<double>::max)();
    }

    [[nodiscard]] static std::uint64_t steady_now_ns() noexcept
    {
        const auto now =
            std::chrono::steady_clock::now().time_since_epoch();
        const auto ns =
            std::chrono::duration_cast<std::chrono::nanoseconds>(now).count();
        return ns > 0 ? static_cast<std::uint64_t>(ns) : 0U;
    }

    [[nodiscard]] static double nearest_rank_percentile(
        const std::vector<double>& sorted,
        const double quantile) noexcept
    {
        if (sorted.empty()) {
            return 0.0;
        }
        const double rank =
            std::ceil(quantile * static_cast<double>(sorted.size()));
        const std::size_t one_based = rank < 1.0
            ? 1U
            : static_cast<std::size_t>(rank);
        const std::size_t index =
            (std::min)(one_based - 1U, sorted.size() - 1U);
        return sorted[index];
    }

    static void sort_profiles(
        std::vector<NodeProfile>& profiles,
        const NodeSortBy sort_by)
    {
        std::ranges::sort(
            profiles,
            [sort_by](const NodeProfile& a, const NodeProfile& b) {
                switch (sort_by) {
                case NodeSortBy::TotalTimeDescending:
                    if (a.total_ms != b.total_ms) {
                        return a.total_ms > b.total_ms;
                    }
                    break;
                case NodeSortBy::AverageTimeDescending:
                    if (a.average_ms() != b.average_ms()) {
                        return a.average_ms() > b.average_ms();
                    }
                    break;
                case NodeSortBy::MaxTimeDescending:
                    if (a.max_ms != b.max_ms) {
                        return a.max_ms > b.max_ms;
                    }
                    break;
                case NodeSortBy::CallsDescending:
                    if (a.calls != b.calls) {
                        return a.calls > b.calls;
                    }
                    break;
                case NodeSortBy::FailureRateDescending:
                    if (a.failure_rate_percent() != b.failure_rate_percent()) {
                        return a.failure_rate_percent() >
                            b.failure_rate_percent();
                    }
                    break;
                case NodeSortBy::NodeIdAscending:
                    break;
                }
                if (a.graph_id != b.graph_id) {
                    return a.graph_id < b.graph_id;
                }
                return a.node_id < b.node_id;
            });
    }

    [[nodiscard]] bool should_sample_scope() noexcept
    {
        if (!enabled()) {
            return false;
        }
        const std::uint32_t stride =
            sample_stride_.load(std::memory_order_relaxed);
        if (stride <= 1U) {
            return true;
        }
        const std::uint64_t ticket =
            stride_counter_.fetch_add(1U, std::memory_order_relaxed);
        return (ticket % static_cast<std::uint64_t>(stride)) == 0U;
    }

    void increment_dropped_locked() noexcept
    {
        if (dropped_samples_ != (std::numeric_limits<std::size_t>::max)()) {
            ++dropped_samples_;
        }
    }

    bool record_locked(const NodeTimingSample& sample)
    {
        const ProfileKey key{sample.graph_id, sample.node_id};
        auto it = profiles_.find(key);
        if (it == profiles_.end()) {
            if (profiles_.size() >= options_.max_profiles) {
                increment_dropped_locked();
                return false;
            }
            NodeProfile created;
            created.graph_id = sample.graph_id;
            created.node_id = sample.node_id;
            created.calls = 1U;
            created.failures = sample.failed ? 1U : 0U;
            created.total_ms = sample.elapsed_ms;
            created.min_ms = sample.elapsed_ms;
            created.max_ms = sample.elapsed_ms;
            created.mean_ms = sample.elapsed_ms;
            created.ema_ms = sample.elapsed_ms;
            created.last_ms = sample.elapsed_ms;
            profiles_.emplace(key, created);
        } else {
            NodeProfile& p = it->second;
            p.calls = saturating_add(p.calls, 1U);
            if (sample.failed) {
                p.failures = saturating_add(p.failures, 1U);
            }
            p.total_ms = saturating_add_double(p.total_ms, sample.elapsed_ms);
            p.min_ms = (std::min)(p.min_ms, sample.elapsed_ms);
            p.max_ms = (std::max)(p.max_ms, sample.elapsed_ms);
            p.mean_ms = p.total_ms / static_cast<double>(p.calls);
            p.ema_ms = options_.ema_alpha * sample.elapsed_ms +
                (1.0 - options_.ema_alpha) * p.ema_ms;
            p.last_ms = sample.elapsed_ms;
        }

        if (options_.max_node_history != 0U) {
            const std::uint64_t seq = saturating_add(node_history_counter_, 1U);
            node_history_.push_back(NodeExecutionHistoryEntry{
                seq,
                steady_now_ns(),
                sample.graph_id,
                sample.node_id,
                sample.elapsed_ms,
                sample.failed
            });
            node_history_counter_ = seq;
            while (node_history_.size() > options_.max_node_history) {
                node_history_.pop_front();
            }
        }
        return true;
    }

    [[nodiscard]] ProfilerSummary summarize_locked(
        const GraphId graph) const
    {
        ProfilerSummary result;
        for (const auto& [key, profile] : profiles_) {
            if (graph != 0U && key.graph != graph) {
                continue;
            }
            ++result.node_count;
            result.total_calls =
                saturating_add(result.total_calls, profile.calls);
            result.total_failures =
                saturating_add(result.total_failures, profile.failures);
            result.total_time_ms =
                saturating_add_double(result.total_time_ms, profile.total_ms);
            if (result.slowest_node.node_id == 0U ||
                profile.total_ms > result.slowest_node.total_ms)
            {
                result.slowest_node = profile;
            }
        }
        return result;
    }

    void trim_locked()
    {
        while (node_history_.size() > options_.max_node_history) {
            node_history_.pop_front();
        }
        while (frame_history_.size() > options_.max_frame_history) {
            frame_history_.pop_front();
        }
        while (resource_history_.size() > options_.max_resource_history) {
            resource_history_.pop_front();
        }
    }

    mutable std::mutex mutex_;
    ProfilerOptions options_{};
    std::atomic<bool> enabled_{true};
    std::atomic<std::uint32_t> sample_stride_{1U};
    std::atomic<std::uint64_t> stride_counter_{0U};

    std::unordered_map<ProfileKey, NodeProfile, ProfileKeyHash> profiles_;
    std::deque<NodeExecutionHistoryEntry> node_history_;
    std::deque<FrameTimingSample> frame_history_;
    std::deque<ResourceUsageSample> resource_history_;

    std::size_t dropped_samples_ = 0U;
    std::uint64_t node_history_counter_ = 0U;
    std::uint64_t frame_counter_ = 0U;
};

} // namespace mtb::blueprint