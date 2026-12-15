#pragma once
// Shared Core node-level Blueprint profiler & diagnostics. C++20, header-only.
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <iomanip>
#include <ios>
#include <limits>
#include <locale>
#include <mutex>
#include <optional>
#include <ostream>
#include <ranges>
#include <span>
#include <string>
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

enum class NodeSortBy : std::uint8_t {
    TotalMsDescending,
    MaxMsDescending,
    MeanMsDescending,
    EmaMsDescending,
    CallsDescending,
    FailureRateDescending
};

[[nodiscard]] constexpr std::string_view
node_sort_by_name(NodeSortBy sort_by) noexcept
{
    using enum NodeSortBy;

    switch (sort_by) {
        case TotalMsDescending: return "TotalMsDescending";
        case MaxMsDescending: return "MaxMsDescending";
        case MeanMsDescending: return "MeanMsDescending";
        case EmaMsDescending: return "EmaMsDescending";
        case CallsDescending: return "CallsDescending";
        case FailureRateDescending:
            return "FailureRateDescending";
    }

    return "Unknown";
}

struct NodeTimingSample {
    GraphId graph_id = 0;
    NodeId node_id = 0;
    double elapsed_ms = 0.0;
    bool failed = false;
};

struct NodeProfile {
    GraphId graph_id = 0, node_id = 0;
    std::uint64_t calls = 0, failures = 0;
    double total_ms = 0, min_ms = 0, max_ms = 0;
    double mean_ms = 0, ema_ms = 0, last_ms = 0;

    [[nodiscard]] double average_ms() const noexcept {
        return calls ? total_ms / static_cast<double>(calls) : 0;
    }

    [[nodiscard]] double failure_rate_percent() const noexcept {
        return calls
            ? 100.0 * static_cast<double>(failures) /
                static_cast<double>(calls)
            : 0;
    }
};

struct ProfilerSummary {
    std::size_t node_count = 0;
    std::uint64_t total_calls = 0, total_failures = 0;
    double total_time_ms = 0;
    NodeProfile slowest_node{};
};

struct GraphSummaryEntry {
    GraphId graph_id = 0;
    ProfilerSummary summary{};
};

struct HistoricalNodeSample {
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
    double frame_time_ms = 0.0;
    double graph_execution_ms = 0.0;
    std::uint32_t executed_nodes = 0;
};

struct FrameTimingSummary {
    std::size_t sample_count = 0;
    double min_frame_ms = 0.0;
    double max_frame_ms = 0.0;
    double mean_frame_ms = 0.0;
    double p95_frame_ms = 0.0;
    double p99_frame_ms = 0.0;
    double latest_frame_ms = 0.0;
    double average_fps = 0.0;
};

struct ResourceUsageSample {
    std::uint64_t timestamp_ns = 0;
    double cpu_utilization_percent = 0.0;
    std::uint64_t process_memory_bytes = 0;
    std::uint64_t working_set_bytes = 0;
    std::uint64_t blueprint_memory_bytes = 0;
    std::uint32_t active_threads = 0;
};

struct ProfilerOptions {
    double ema_alpha = 0.20;
    std::size_t max_profiles = 65'536U;
    std::size_t max_node_history = 1024U;
    std::size_t max_frame_history = 512U;
    std::size_t max_resource_history = 256U;
    std::uint32_t sample_stride = 1U;
    bool enabled = true;
    bool record_history = true;
};

struct ProfilerDiagnosticsSnapshot {
    bool enabled = true;
    bool history_enabled = true;
    std::uint32_t sample_stride = 1U;
    ProfilerSummary overall_summary{};
    FrameTimingSummary frame_summary{};
    std::optional<ResourceUsageSample> latest_resource;
    std::vector<NodeProfile> slowest_nodes;
    std::vector<GraphSummaryEntry> graph_summaries;
    std::size_t node_history_count = 0;
    std::size_t frame_history_count = 0;
    std::size_t resource_history_count = 0;
    std::size_t dropped_samples = 0;
    std::size_t estimated_memory_bytes = 0;
};

class BlueprintProfiler final {
public:
    static constexpr double default_ema_alpha = 0.20;
    static constexpr std::size_t default_max_profiles = 65'536U;
    static constexpr std::size_t default_max_node_history = 1024U;
    static constexpr std::size_t default_max_frame_history = 512U;
    static constexpr std::size_t default_max_resource_history = 256U;

    explicit BlueprintProfiler(
        double alpha = default_ema_alpha,
        std::size_t max_profiles = default_max_profiles)
        : alpha_(clamp_alpha(alpha)),
          max_profiles_(max_profiles) {}

    explicit BlueprintProfiler(const ProfilerOptions& opts)
        : alpha_(clamp_alpha(opts.ema_alpha)),
          max_profiles_(opts.max_profiles),
          max_node_history_(opts.max_node_history),
          max_frame_history_(opts.max_frame_history),
          max_resource_history_(opts.max_resource_history),
          enabled_(opts.enabled),
          history_enabled_(opts.record_history),
          sample_stride_(opts.sample_stride == 0U ? 1U : opts.sample_stride) {}

    BlueprintProfiler(const BlueprintProfiler&) = delete;
    BlueprintProfiler& operator=(const BlueprintProfiler&) = delete;
    BlueprintProfiler(BlueprintProfiler&&) = delete;
    BlueprintProfiler& operator=(BlueprintProfiler&&) = delete;

    bool record(
        GraphId g, NodeId n, double ms, bool failed = false)
    {
        if (!enabled_.load(std::memory_order_relaxed)) {
            return false;
        }

        if (!g || !n || !std::isfinite(ms) || ms < 0.0) {
            return false;
        }

        std::lock_guard<std::mutex> lock(mutex_);
        return record_locked(g, n, ms, failed);
    }

    std::size_t record_batch(
        std::span<const NodeTimingSample> samples)
    {
        if (samples.empty() ||
            !enabled_.load(std::memory_order_relaxed)) {
            return 0U;
        }

        std::lock_guard<std::mutex> lock(mutex_);
        std::size_t accepted = 0U;

        for (const auto& sample : samples) {
            if (sample.graph_id != 0U &&
                sample.node_id != 0U &&
                std::isfinite(sample.elapsed_ms) &&
                sample.elapsed_ms >= 0.0 &&
                record_locked(
                    sample.graph_id,
                    sample.node_id,
                    sample.elapsed_ms,
                    sample.failed)) {
                ++accepted;
            }
        }

        return accepted;
    }

    bool record_frame_time(
        double frame_time_ms,
        double graph_execution_ms = 0.0,
        GraphId graph_id = 0U,
        std::uint32_t executed_nodes = 0U,
        std::uint64_t timestamp_ns = 0U)
    {
        if (!enabled_.load(std::memory_order_relaxed) ||
            !std::isfinite(frame_time_ms) ||
            frame_time_ms < 0.0 ||
            !std::isfinite(graph_execution_ms) ||
            graph_execution_ms < 0.0) {
            return false;
        }

        std::lock_guard<std::mutex> lock(mutex_);
        if (max_frame_history_ == 0U) {
            return false;
        }

        try {
            const FrameTimingSample entry{
                next_frame_index_++,
                timestamp_ns != 0U ? timestamp_ns : now_ns(),
                graph_id,
                frame_time_ms,
                graph_execution_ms,
                executed_nodes};

            frame_history_.push_back(entry);
            while (frame_history_.size() > max_frame_history_) {
                frame_history_.pop_front();
            }
            return true;
        }
        catch (...) {
            return false;
        }
    }

    bool record_resource_usage(const ResourceUsageSample& sample)
    {
        if (!enabled_.load(std::memory_order_relaxed) ||
            !std::isfinite(sample.cpu_utilization_percent) ||
            sample.cpu_utilization_percent < 0.0 ||
            sample.cpu_utilization_percent > 100.0) {
            return false;
        }

        std::lock_guard<std::mutex> lock(mutex_);
        if (max_resource_history_ == 0U) {
            return false;
        }

        try {
            auto entry = sample;
            if (entry.timestamp_ns == 0U) {
                entry.timestamp_ns = now_ns();
            }

            resource_history_.push_back(entry);
            while (resource_history_.size() > max_resource_history_) {
                resource_history_.pop_front();
            }
            return true;
        }
        catch (...) {
            return false;
        }
    }

    class Scope final {
    public:
        Scope(
            BlueprintProfiler& p,
            GraphId g,
            NodeId n) noexcept
            : owner_(p.should_sample_scope() ? &p : nullptr),
              graph_(g),
              node_(n),
              start_(owner_ != nullptr ? Clock::now() : Clock::time_point{}) {}

        Scope(
            BlueprintProfiler& p,
            GraphId g,
            NodeId n,
            bool& failed) noexcept
            : Scope(p, g, n)
        {
            failed_ = &failed;
        }

        ~Scope() noexcept {
            if (!owner_) {
                return;
            }

            try {
                const double raw_ms =
                    std::chrono::duration<double, std::milli>(
                        Clock::now() - start_).count();
                const double ms = (std::max)(0.0, raw_ms);

                (void)owner_->record(
                    graph_, node_, ms,
                    failed_ && *failed_);
            }
            catch (...) {
                // Profiling must never terminate graph execution.
            }
        }

        Scope(const Scope&) = delete;
        Scope& operator=(const Scope&) = delete;

        Scope(Scope&& other) noexcept
            : owner_(other.owner_),
              graph_(other.graph_),
              node_(other.node_),
              start_(other.start_),
              failed_(other.failed_)
        {
            other.owner_ = nullptr;
        }

        Scope& operator=(Scope&&) = delete;

    private:
        using Clock = std::chrono::steady_clock;

        BlueprintProfiler* owner_;
        GraphId graph_;
        NodeId node_;
        Clock::time_point start_;
        bool* failed_ = nullptr;
    };

    class FrameScope final {
    public:
        FrameScope(
            BlueprintProfiler& p,
            GraphId g = 0U,
            std::uint32_t executed_nodes = 0U) noexcept
            : owner_(p.enabled() ? &p : nullptr),
              graph_(g),
              executed_nodes_(executed_nodes),
              start_(owner_ != nullptr ? Clock::now() : Clock::time_point{}) {}

        ~FrameScope() noexcept {
            if (!owner_) {
                return;
            }

            try {
                const double raw_ms =
                    std::chrono::duration<double, std::milli>(
                        Clock::now() - start_).count();
                const double ms = (std::max)(0.0, raw_ms);

                (void)owner_->record_frame_time(
                    ms, ms, graph_, executed_nodes_);
            }
            catch (...) {
            }
        }

        void set_executed_nodes(std::uint32_t count) noexcept {
            executed_nodes_ = count;
        }

        FrameScope(const FrameScope&) = delete;
        FrameScope& operator=(const FrameScope&) = delete;

        FrameScope(FrameScope&& other) noexcept
            : owner_(other.owner_),
              graph_(other.graph_),
              executed_nodes_(other.executed_nodes_),
              start_(other.start_)
        {
            other.owner_ = nullptr;
        }

        FrameScope& operator=(FrameScope&&) = delete;

    private:
        using Clock = std::chrono::steady_clock;

        BlueprintProfiler* owner_;
        GraphId graph_;
        std::uint32_t executed_nodes_;
        Clock::time_point start_;
    };

    [[nodiscard]] Scope measure(GraphId g, NodeId n) noexcept {
        return Scope(*this, g, n);
    }

    [[nodiscard]] Scope measure(
        GraphId g, NodeId n, bool& failed) noexcept {
        return Scope(*this, g, n, failed);
    }

    [[nodiscard]] FrameScope measure_frame(
        GraphId g = 0U,
        std::uint32_t executed_nodes = 0U) noexcept
    {
        return FrameScope(*this, g, executed_nodes);
    }

    bool find(
        GraphId g, NodeId n, NodeProfile& out) const
    {
        std::lock_guard<std::mutex> lock(mutex_);
        const auto i = profiles_.find(Key{g, n});

        if (i == profiles_.end()) {
            return false;
        }

        out = i->second;
        return true;
    }

    [[nodiscard]] std::vector<NodeProfile> snapshot(
        GraphId g = 0) const
    {
        return snapshot(g, NodeSortBy::TotalMsDescending, 0U);
    }

    [[nodiscard]] std::vector<NodeProfile> snapshot(
        GraphId g,
        NodeSortBy sort_by,
        std::size_t limit = 0U) const
    {
        std::lock_guard<std::mutex> lock(mutex_);
        return collect_sorted_locked(g, sort_by, limit);
    }

    [[nodiscard]] std::vector<NodeProfile> slowest_nodes(
        GraphId g = 0,
        std::size_t limit = 10U) const
    {
        return snapshot(g, NodeSortBy::TotalMsDescending, limit);
    }

    [[nodiscard]] ProfilerSummary summary(GraphId g = 0) const {
        std::lock_guard<std::mutex> lock(mutex_);
        return compute_summary_locked(g);
    }

    [[nodiscard]] std::vector<GraphSummaryEntry>
    graph_summaries() const
    {
        std::lock_guard<std::mutex> lock(mutex_);
        return compute_graph_summaries_locked();
    }

    [[nodiscard]] std::vector<HistoricalNodeSample>
    node_history(
        GraphId g = 0,
        NodeId n = 0,
        std::size_t limit = 0U) const
    {
        std::lock_guard<std::mutex> lock(mutex_);
        std::vector<HistoricalNodeSample> out;
        out.reserve(
            limit == 0U
                ? node_history_.size()
                : (std::min)(limit, node_history_.size()));

        for (const auto& entry : node_history_) {
            if ((!g || entry.graph_id == g) &&
                (!n || entry.node_id == n)) {
                out.push_back(entry);
            }
        }

        if (limit != 0U && out.size() > limit) {
            const auto drop = static_cast<std::ptrdiff_t>(
                out.size() - limit);
            out.erase(out.begin(), out.begin() + drop);
        }

        return out;
    }

    [[nodiscard]] std::vector<FrameTimingSample>
    frame_history(
        GraphId g = 0,
        std::size_t limit = 0U) const
    {
        std::lock_guard<std::mutex> lock(mutex_);
        std::vector<FrameTimingSample> out;
        out.reserve(
            limit == 0U
                ? frame_history_.size()
                : (std::min)(limit, frame_history_.size()));

        for (const auto& entry : frame_history_) {
            if (!g || entry.graph_id == g) {
                out.push_back(entry);
            }
        }

        if (limit != 0U && out.size() > limit) {
            const auto drop = static_cast<std::ptrdiff_t>(
                out.size() - limit);
            out.erase(out.begin(), out.begin() + drop);
        }

        return out;
    }

    [[nodiscard]] FrameTimingSummary frame_summary(
        GraphId g = 0) const
    {
        std::lock_guard<std::mutex> lock(mutex_);
        return compute_frame_summary_locked(g);
    }

    [[nodiscard]] std::optional<ResourceUsageSample>
    latest_resource_usage() const
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (resource_history_.empty()) {
            return std::nullopt;
        }
        return resource_history_.back();
    }

    [[nodiscard]] std::vector<ResourceUsageSample>
    resource_history(std::size_t limit = 0U) const
    {
        std::lock_guard<std::mutex> lock(mutex_);
        const auto count = limit == 0U
            ? resource_history_.size()
            : (std::min)(limit, resource_history_.size());

        std::vector<ResourceUsageSample> out;
        out.reserve(count);

        const auto start = resource_history_.end() -
            static_cast<std::ptrdiff_t>(count);
        for (auto it = start; it != resource_history_.end(); ++it) {
            out.push_back(*it);
        }

        return out;
    }

    [[nodiscard]] ProfilerDiagnosticsSnapshot
    diagnostics_snapshot(
        GraphId g = 0,
        std::size_t top_nodes_limit = 10U) const
    {
        std::lock_guard<std::mutex> lock(mutex_);

        ProfilerDiagnosticsSnapshot diag;
        diag.enabled = enabled_.load(std::memory_order_relaxed);
        diag.history_enabled =
            history_enabled_.load(std::memory_order_relaxed);
        diag.sample_stride =
            sample_stride_.load(std::memory_order_relaxed);
        diag.overall_summary = compute_summary_locked(g);
        diag.frame_summary = compute_frame_summary_locked(g);
        if (!resource_history_.empty()) {
            diag.latest_resource = resource_history_.back();
        }
        diag.slowest_nodes = collect_sorted_locked(
            g, NodeSortBy::TotalMsDescending, top_nodes_limit);
        diag.graph_summaries = compute_graph_summaries_locked();
        diag.node_history_count = node_history_.size();
        diag.frame_history_count = frame_history_.size();
        diag.resource_history_count = resource_history_.size();
        diag.dropped_samples = dropped_samples_;
        diag.estimated_memory_bytes =
            estimate_memory_bytes_locked();

        return diag;
    }

    bool export_csv(
        std::ostream& out, GraphId g = 0) const
    {
        const auto list = snapshot(g);
        const StreamStateGuard guard(out);

        out
            << "graph_id,node_id,calls,failures,total_ms,"
            << "average_ms,min_ms,max_ms,mean_ms,ema_ms,"
            << "last_ms,failure_rate_percent\n"
            << std::setprecision(12);

        for (const auto& p : list) {
            out
                << p.graph_id << ','
                << p.node_id << ','
                << p.calls << ','
                << p.failures << ','
                << p.total_ms << ','
                << p.average_ms() << ','
                << p.min_ms << ','
                << p.max_ms << ','
                << p.mean_ms << ','
                << p.ema_ms << ','
                << p.last_ms << ','
                << p.failure_rate_percent() << '\n';
        }

        return static_cast<bool>(out);
    }

    bool export_frame_csv(
        std::ostream& out, GraphId g = 0) const
    {
        const auto frames = frame_history(g);
        const StreamStateGuard guard(out);

        out
            << "frame_index,timestamp_ns,graph_id,"
            << "frame_time_ms,graph_execution_ms,"
            << "executed_nodes\n"
            << std::setprecision(12);

        for (const auto& f : frames) {
            out
                << f.frame_index << ','
                << f.timestamp_ns << ','
                << f.graph_id << ','
                << f.frame_time_ms << ','
                << f.graph_execution_ms << ','
                << f.executed_nodes << '\n';
        }

        return static_cast<bool>(out);
    }

    bool export_json(
        std::ostream& out,
        GraphId g = 0,
        std::size_t history_limit = 128U) const
    {
        const auto diag = diagnostics_snapshot(g, 0U);
        const auto frames = frame_history(g, history_limit);
        const auto history = node_history(g, 0U, history_limit);
        const StreamStateGuard guard(out);

        out << std::setprecision(12)
            << "{\n"
            << "  \"enabled\": "
            << (diag.enabled ? "true" : "false") << ",\n"
            << "  \"history_enabled\": "
            << (diag.history_enabled ? "true" : "false") << ",\n"
            << "  \"sample_stride\": "
            << diag.sample_stride << ",\n"
            << "  \"dropped_samples\": "
            << diag.dropped_samples << ",\n"
            << "  \"estimated_memory_bytes\": "
            << diag.estimated_memory_bytes << ",\n"
            << "  \"summary\": {\n"
            << "    \"node_count\": "
            << diag.overall_summary.node_count << ",\n"
            << "    \"total_calls\": "
            << diag.overall_summary.total_calls << ",\n"
            << "    \"total_failures\": "
            << diag.overall_summary.total_failures << ",\n"
            << "    \"total_time_ms\": "
            << diag.overall_summary.total_time_ms << "\n"
            << "  },\n"
            << "  \"frame_summary\": {\n"
            << "    \"sample_count\": "
            << diag.frame_summary.sample_count << ",\n"
            << "    \"min_frame_ms\": "
            << diag.frame_summary.min_frame_ms << ",\n"
            << "    \"max_frame_ms\": "
            << diag.frame_summary.max_frame_ms << ",\n"
            << "    \"mean_frame_ms\": "
            << diag.frame_summary.mean_frame_ms << ",\n"
            << "    \"p95_frame_ms\": "
            << diag.frame_summary.p95_frame_ms << ",\n"
            << "    \"p99_frame_ms\": "
            << diag.frame_summary.p99_frame_ms << ",\n"
            << "    \"average_fps\": "
            << diag.frame_summary.average_fps << "\n"
            << "  },\n"
            << "  \"resource\": ";

        if (diag.latest_resource.has_value()) {
            const auto& r = *diag.latest_resource;
            out << "{\n"
                << "    \"timestamp_ns\": "
                << r.timestamp_ns << ",\n"
                << "    \"cpu_utilization_percent\": "
                << r.cpu_utilization_percent << ",\n"
                << "    \"process_memory_bytes\": "
                << r.process_memory_bytes << ",\n"
                << "    \"working_set_bytes\": "
                << r.working_set_bytes << ",\n"
                << "    \"blueprint_memory_bytes\": "
                << r.blueprint_memory_bytes << ",\n"
                << "    \"active_threads\": "
                << r.active_threads << "\n"
                << "  },\n";
        }
        else {
            out << "null,\n";
        }

        out << "  \"nodes\": [\n";
        for (std::size_t idx = 0U;
             idx < diag.slowest_nodes.size();
             ++idx) {
            const auto& p = diag.slowest_nodes[idx];
            out << "    {\"graph_id\": " << p.graph_id
                << ", \"node_id\": " << p.node_id
                << ", \"calls\": " << p.calls
                << ", \"failures\": " << p.failures
                << ", \"total_ms\": " << p.total_ms
                << ", \"average_ms\": " << p.average_ms()
                << ", \"min_ms\": " << p.min_ms
                << ", \"max_ms\": " << p.max_ms
                << ", \"mean_ms\": " << p.mean_ms
                << ", \"ema_ms\": " << p.ema_ms
                << ", \"last_ms\": " << p.last_ms
                << ", \"failure_rate_percent\": "
                << p.failure_rate_percent() << '}';
            if (idx + 1U < diag.slowest_nodes.size()) {
                out << ',';
            }
            out << '\n';
        }
        out << "  ],\n";

        out << "  \"frame_history\": [\n";
        for (std::size_t idx = 0U; idx < frames.size(); ++idx) {
            const auto& f = frames[idx];
            out << "    {\"frame_index\": " << f.frame_index
                << ", \"timestamp_ns\": " << f.timestamp_ns
                << ", \"graph_id\": " << f.graph_id
                << ", \"frame_time_ms\": " << f.frame_time_ms
                << ", \"graph_execution_ms\": "
                << f.graph_execution_ms
                << ", \"executed_nodes\": " << f.executed_nodes
                << '}';
            if (idx + 1U < frames.size()) {
                out << ',';
            }
            out << '\n';
        }
        out << "  ],\n";

        out << "  \"node_history\": [\n";
        for (std::size_t idx = 0U; idx < history.size(); ++idx) {
            const auto& h = history[idx];
            out << "    {\"sequence\": " << h.sequence
                << ", \"timestamp_ns\": " << h.timestamp_ns
                << ", \"graph_id\": " << h.graph_id
                << ", \"node_id\": " << h.node_id
                << ", \"elapsed_ms\": " << h.elapsed_ms
                << ", \"failed\": "
                << (h.failed ? "true" : "false") << '}';
            if (idx + 1U < history.size()) {
                out << ',';
            }
            out << '\n';
        }
        out << "  ]\n}\n";

        return static_cast<bool>(out);
    }

    void reset(GraphId g = 0) {
        std::lock_guard<std::mutex> lock(mutex_);

        if (!g) {
            profiles_.clear();
            node_history_.clear();
            frame_history_.clear();
            resource_history_.clear();
            dropped_samples_ = 0U;
            next_history_sequence_ = 1U;
            next_frame_index_ = 0U;
            return;
        }

        for (auto i = profiles_.begin();
             i != profiles_.end();) {
            if (i->first.graph == g) {
                i = profiles_.erase(i);
            }
            else {
                ++i;
            }
        }

        std::erase_if(
            node_history_,
            [g](const HistoricalNodeSample& entry) {
                return entry.graph_id == g;
            });

        std::erase_if(
            frame_history_,
            [g](const FrameTimingSample& entry) {
                return entry.graph_id == g;
            });
    }

    void clear_history() {
        std::lock_guard<std::mutex> lock(mutex_);
        node_history_.clear();
        frame_history_.clear();
        resource_history_.clear();
    }

    void set_enabled(bool enabled) noexcept {
        enabled_.store(enabled, std::memory_order_relaxed);
    }

    [[nodiscard]] bool enabled() const noexcept {
        return enabled_.load(std::memory_order_relaxed);
    }

    void set_history_enabled(bool enabled) noexcept {
        history_enabled_.store(enabled, std::memory_order_relaxed);
    }

    [[nodiscard]] bool history_enabled() const noexcept {
        return history_enabled_.load(std::memory_order_relaxed);
    }

    void set_sample_stride(std::uint32_t stride) noexcept {
        sample_stride_.store(
            stride == 0U ? 1U : stride,
            std::memory_order_relaxed);
    }

    [[nodiscard]] std::uint32_t sample_stride() const noexcept {
        return sample_stride_.load(std::memory_order_relaxed);
    }

    void configure(const ProfilerOptions& opts) {
        std::lock_guard<std::mutex> lock(mutex_);

        alpha_ = clamp_alpha(opts.ema_alpha);
        max_profiles_ = opts.max_profiles;
        max_node_history_ = opts.max_node_history;
        max_frame_history_ = opts.max_frame_history;
        max_resource_history_ = opts.max_resource_history;

        while (node_history_.size() > max_node_history_) {
            node_history_.pop_front();
        }
        while (frame_history_.size() > max_frame_history_) {
            frame_history_.pop_front();
        }
        while (resource_history_.size() > max_resource_history_) {
            resource_history_.pop_front();
        }

        enabled_.store(opts.enabled, std::memory_order_relaxed);
        history_enabled_.store(
            opts.record_history, std::memory_order_relaxed);
        sample_stride_.store(
            opts.sample_stride == 0U ? 1U : opts.sample_stride,
            std::memory_order_relaxed);
    }

    [[nodiscard]] ProfilerOptions options() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return ProfilerOptions{
            alpha_,
            max_profiles_,
            max_node_history_,
            max_frame_history_,
            max_resource_history_,
            sample_stride_.load(std::memory_order_relaxed),
            enabled_.load(std::memory_order_relaxed),
            history_enabled_.load(std::memory_order_relaxed)};
    }

    [[nodiscard]] double ema_alpha() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return alpha_;
    }

    [[nodiscard]] std::size_t max_profiles() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return max_profiles_;
    }

    [[nodiscard]] std::size_t dropped_samples() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return dropped_samples_;
    }

    [[nodiscard]] std::size_t estimated_memory_bytes() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return estimate_memory_bytes_locked();
    }

private:
    struct StreamStateGuard final {
        std::ostream& stream;
        std::locale old_locale;
        std::ios_base::fmtflags old_flags;
        std::streamsize old_precision;

        explicit StreamStateGuard(std::ostream& target)
            : stream(target),
              old_locale(target.getloc()),
              old_flags(target.flags()),
              old_precision(target.precision())
        {
            stream.imbue(std::locale::classic());
        }

        ~StreamStateGuard() {
            try {
                stream.imbue(old_locale);
                stream.flags(old_flags);
                stream.precision(old_precision);
            }
            catch (...) {
            }
        }

        StreamStateGuard(const StreamStateGuard&) = delete;
        StreamStateGuard& operator=(const StreamStateGuard&) = delete;
    };

    [[nodiscard]] static double clamp_alpha(double alpha) noexcept {
        return std::isfinite(alpha)
            ? (std::max)(0.01, (std::min)(1.0, alpha))
            : default_ema_alpha;
    }

    [[nodiscard]] static constexpr std::uint64_t saturating_add(
        std::uint64_t a,
        std::uint64_t b) noexcept
    {
        return b >
            (std::numeric_limits<std::uint64_t>::max)() - a
            ? (std::numeric_limits<std::uint64_t>::max)()
            : a + b;
    }

    [[nodiscard]] static std::uint64_t now_ns() noexcept {
        const auto count = std::chrono::duration_cast<
            std::chrono::nanoseconds>(
            std::chrono::steady_clock::now().time_since_epoch())
            .count();

        return count > 0
            ? static_cast<std::uint64_t>(count)
            : 0U;
    }

    [[nodiscard]] bool should_sample_scope() noexcept {
        if (!enabled_.load(std::memory_order_relaxed)) {
            return false;
        }

        const auto stride =
            sample_stride_.load(std::memory_order_relaxed);
        if (stride <= 1U) {
            return true;
        }

        return (scope_counter_.fetch_add(
                    1U, std::memory_order_relaxed) %
                stride) == 0U;
    }

    bool record_locked(
        GraphId g, NodeId n, double ms, bool failed)
    {
        const Key key{g, n};
        auto it = profiles_.find(key);

        if (it == profiles_.end()) {
            if (max_profiles_ == 0U ||
                profiles_.size() >= max_profiles_) {
                increment_dropped_locked();
                return false;
            }

            try {
                it = profiles_.try_emplace(key).first;
            }
            catch (...) {
                increment_dropped_locked();
                return false;
            }
        }

        auto& p = it->second;

        if (p.calls == (std::numeric_limits<std::uint64_t>::max)() ||
            !std::isfinite(p.total_ms + ms)) {
            increment_dropped_locked();
            return false;
        }

        if (!p.calls) {
            p.graph_id = g;
            p.node_id = n;
            p.min_ms = p.max_ms = p.mean_ms = p.ema_ms = ms;
        }
        else {
            p.min_ms = (std::min)(p.min_ms, ms);
            p.max_ms = (std::max)(p.max_ms, ms);
            p.mean_ms +=
                (ms - p.mean_ms) /
                static_cast<double>(p.calls + 1U);
            p.ema_ms =
                alpha_ * ms + (1.0 - alpha_) * p.ema_ms;
        }

        ++p.calls;
        if (failed) {
            ++p.failures;
        }

        p.last_ms = ms;
        p.total_ms += ms;

        if (history_enabled_.load(std::memory_order_relaxed) &&
            max_node_history_ > 0U) {
            try {
                node_history_.push_back(HistoricalNodeSample{
                    next_history_sequence_++,
                    now_ns(),
                    g,
                    n,
                    ms,
                    failed});

                while (node_history_.size() > max_node_history_) {
                    node_history_.pop_front();
                }
            }
            catch (...) {
                // Keep aggregate profile even if history buffer allocation fails.
            }
        }

        return true;
    }

    [[nodiscard]] std::vector<NodeProfile>
    collect_sorted_locked(
        GraphId g,
        NodeSortBy sort_by,
        std::size_t limit) const
    {
        std::vector<NodeProfile> out;
        out.reserve(profiles_.size());

        for (const auto& x : profiles_) {
            if (!g || x.first.graph == g) {
                out.push_back(x.second);
            }
        }

        std::ranges::sort(
            out,
            [sort_by](const NodeProfile& a, const NodeProfile& b) {
                using enum NodeSortBy;

                switch (sort_by) {
                    case TotalMsDescending:
                        if (a.total_ms != b.total_ms) {
                            return a.total_ms > b.total_ms;
                        }
                        break;
                    case MaxMsDescending:
                        if (a.max_ms != b.max_ms) {
                            return a.max_ms > b.max_ms;
                        }
                        break;
                    case MeanMsDescending:
                        if (a.mean_ms != b.mean_ms) {
                            return a.mean_ms > b.mean_ms;
                        }
                        break;
                    case EmaMsDescending:
                        if (a.ema_ms != b.ema_ms) {
                            return a.ema_ms > b.ema_ms;
                        }
                        break;
                    case CallsDescending:
                        if (a.calls != b.calls) {
                            return a.calls > b.calls;
                        }
                        break;
                    case FailureRateDescending: {
                        const double rate_a =
                            a.failure_rate_percent();
                        const double rate_b =
                            b.failure_rate_percent();
                        if (rate_a != rate_b) {
                            return rate_a > rate_b;
                        }
                        if (a.failures != b.failures) {
                            return a.failures > b.failures;
                        }
                        break;
                    }
                }

                if (a.total_ms != b.total_ms) {
                    return a.total_ms > b.total_ms;
                }
                if (a.graph_id != b.graph_id) {
                    return a.graph_id < b.graph_id;
                }
                return a.node_id < b.node_id;
            });

        if (limit != 0U && out.size() > limit) {
            out.resize(limit);
        }

        return out;
    }

    [[nodiscard]] ProfilerSummary compute_summary_locked(
        GraphId g) const
    {
        ProfilerSummary s;

        for (const auto& entry : profiles_) {
            if (g != 0U && entry.first.graph != g) {
                continue;
            }

            const auto& p = entry.second;
            ++s.node_count;
            s.total_calls = saturating_add(s.total_calls, p.calls);
            s.total_failures = saturating_add(
                s.total_failures, p.failures);

            const double combined = s.total_time_ms + p.total_ms;
            s.total_time_ms = std::isfinite(combined)
                ? combined
                : (std::numeric_limits<double>::max)();

            if (p.calls &&
                (s.slowest_node.calls == 0U ||
                 p.total_ms > s.slowest_node.total_ms)) {
                s.slowest_node = p;
            }
        }

        return s;
    }

    [[nodiscard]] std::vector<GraphSummaryEntry>
    compute_graph_summaries_locked() const
    {
        std::unordered_map<GraphId, ProfilerSummary> grouped;

        for (const auto& entry : profiles_) {
            const auto& p = entry.second;
            auto& s = grouped[entry.first.graph];

            ++s.node_count;
            s.total_calls = saturating_add(s.total_calls, p.calls);
            s.total_failures = saturating_add(
                s.total_failures, p.failures);

            const double combined = s.total_time_ms + p.total_ms;
            s.total_time_ms = std::isfinite(combined)
                ? combined
                : (std::numeric_limits<double>::max)();

            if (p.calls &&
                (s.slowest_node.calls == 0U ||
                 p.total_ms > s.slowest_node.total_ms)) {
                s.slowest_node = p;
            }
        }

        std::vector<GraphSummaryEntry> out;
        out.reserve(grouped.size());
        for (const auto& [graph_id, sum] : grouped) {
            out.push_back(GraphSummaryEntry{graph_id, sum});
        }

        std::ranges::sort(
            out,
            [](const GraphSummaryEntry& a,
               const GraphSummaryEntry& b) {
                if (a.summary.total_time_ms !=
                    b.summary.total_time_ms) {
                    return a.summary.total_time_ms >
                        b.summary.total_time_ms;
                }
                return a.graph_id < b.graph_id;
            });

        return out;
    }

    [[nodiscard]] FrameTimingSummary
    compute_frame_summary_locked(GraphId g) const
    {
        FrameTimingSummary result;
        std::vector<double> times;
        times.reserve(frame_history_.size());

        double sum = 0.0;
        for (const auto& f : frame_history_) {
            if (g != 0U && f.graph_id != g) {
                continue;
            }

            if (times.empty()) {
                result.min_frame_ms = f.frame_time_ms;
                result.max_frame_ms = f.frame_time_ms;
            }
            else {
                result.min_frame_ms = (std::min)(
                    result.min_frame_ms, f.frame_time_ms);
                result.max_frame_ms = (std::max)(
                    result.max_frame_ms, f.frame_time_ms);
            }

            result.latest_frame_ms = f.frame_time_ms;
            sum += f.frame_time_ms;
            times.push_back(f.frame_time_ms);
        }

        if (times.empty()) {
            return result;
        }

        result.sample_count = times.size();
        result.mean_frame_ms =
            sum / static_cast<double>(times.size());
        result.average_fps = result.mean_frame_ms > 0.0
            ? 1000.0 / result.mean_frame_ms
            : 0.0;

        std::ranges::sort(times);

        const auto percentile_at =
            [&times](std::size_t pct) -> double {
            const auto rank =
                ((times.size() * pct) + 99U) / 100U;
            const auto idx = rank > 0U
                ? (std::min)(rank - 1U, times.size() - 1U)
                : 0U;
            return times[idx];
        };

        result.p95_frame_ms = percentile_at(95U);
        result.p99_frame_ms = percentile_at(99U);
        return result;
    }

    [[nodiscard]] std::size_t
    estimate_memory_bytes_locked() const noexcept
    {
        return profiles_.size() *
                   (sizeof(Key) + sizeof(NodeProfile) +
                    sizeof(void*) * 2U) +
               node_history_.size() *
                   sizeof(HistoricalNodeSample) +
               frame_history_.size() *
                   sizeof(FrameTimingSample) +
               resource_history_.size() *
                   sizeof(ResourceUsageSample);
    }

    void increment_dropped_locked() noexcept {
        if (dropped_samples_ !=
            (std::numeric_limits<std::size_t>::max)()) {
            ++dropped_samples_;
        }
    }

    struct Key {
        GraphId graph = 0;
        NodeId node = 0;

        bool operator==(const Key&) const noexcept = default;
    };

    struct Hash {
        std::size_t operator()(const Key& k) const noexcept {
            const auto a = std::hash<GraphId>{}(k.graph);
            const auto b = std::hash<NodeId>{}(k.node);

            if constexpr (sizeof(std::size_t) >= 8U) {
                return a ^ (
                    b + static_cast<std::size_t>(
                            0x9e3779b97f4a7c15ULL) +
                    (a << 6U) + (a >> 2U));
            }
            else {
                return a ^ (
                    b + static_cast<std::size_t>(0x9e3779b9U) +
                    (a << 6U) + (a >> 2U));
            }
        }
    };

    double alpha_;
    std::size_t max_profiles_;
    std::size_t max_node_history_ = default_max_node_history;
    std::size_t max_frame_history_ = default_max_frame_history;
    std::size_t max_resource_history_ =
        default_max_resource_history;

    std::atomic<bool> enabled_{true};
    std::atomic<bool> history_enabled_{true};
    std::atomic<std::uint32_t> sample_stride_{1U};
    std::atomic<std::uint64_t> scope_counter_{0U};

    mutable std::mutex mutex_;
    std::unordered_map<Key, NodeProfile, Hash> profiles_;
    std::deque<HistoricalNodeSample> node_history_;
    std::deque<FrameTimingSample> frame_history_;
    std::deque<ResourceUsageSample> resource_history_;

    std::size_t dropped_samples_ = 0U;
    std::uint64_t next_history_sequence_ = 1U;
    std::uint64_t next_frame_index_ = 0U;
};

} // namespace mtb::blueprint