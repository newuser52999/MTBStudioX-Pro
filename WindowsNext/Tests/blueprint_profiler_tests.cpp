#include "blueprint_profiler.hpp"

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <sstream>
#include <string>
#include <utility>

using namespace mtb::blueprint;

int main()
{
    BlueprintProfiler profiler(0.5, 8U);

    // Reject invalid identifiers and timings without creating profiles.
    if (profiler.record(0U, 1U, 1.0) ||
        profiler.record(1U, 0U, 1.0) ||
        profiler.record(1U, 1U, -1.0) ||
        profiler.record(1U, 1U,
            std::numeric_limits<double>::quiet_NaN()) ||
        profiler.record(1U, 1U,
            std::numeric_limits<double>::infinity()) ||
        profiler.summary().node_count != 0U) {
        return 1;
    }

    // Basic aggregates, EMA, failure accounting and graph filtering.
    if (!profiler.record(1U, 10U, 2.0, false) ||
        !profiler.record(1U, 10U, 4.0, true) ||
        !profiler.record(2U, 20U, 8.0, false)) {
        return 2;
    }

    NodeProfile profile;
    if (!profiler.find(1U, 10U, profile) ||
        profile.calls != 2U ||
        profile.failures != 1U ||
        profile.total_ms != 6.0 ||
        profile.min_ms != 2.0 ||
        profile.max_ms != 4.0 ||
        profile.mean_ms != 3.0 ||
        profile.ema_ms != 3.0 ||
        profile.last_ms != 4.0 ||
        profile.average_ms() != 3.0 ||
        profile.failure_rate_percent() != 50.0) {
        return 3;
    }

    const auto all = profiler.summary();
    const auto graph = profiler.summary(1U);
    if (all.node_count != 2U ||
        all.total_calls != 3U ||
        all.total_failures != 1U ||
        all.total_time_ms != 14.0 ||
        all.slowest_node.graph_id != 2U ||
        graph.node_count != 1U ||
        graph.total_calls != 2U ||
        graph.total_time_ms != 6.0) {
        return 4;
    }

    const auto ordered = profiler.snapshot();
    if (ordered.size() != 2U ||
        ordered.front().graph_id != 2U) {
        return 5;
    }

    // Batch recording accepts valid samples and rejects invalid ones.
    const std::array<NodeTimingSample, 3U> batch{{
        {1U, 11U, 1.5, false},
        {1U, 12U, 2.5, true},
        {0U, 13U, 1.0, false}
    }};
    if (profiler.record_batch(batch) != 2U ||
        profiler.summary(1U).node_count != 3U) {
        return 6;
    }

    // RAII scopes record elapsed time and propagate failure state.
    bool failed = true;
    {
        auto scope = profiler.measure(1U, 14U, failed);
        (void)scope;
    }
    if (!profiler.find(1U, 14U, profile) ||
        profile.calls != 1U ||
        profile.failures != 1U ||
        !std::isfinite(profile.last_ms) ||
        profile.last_ms < 0.0) {
        return 7;
    }

    // Capacity is bounded and rejected new profiles are counted.
    BlueprintProfiler limited(0.5, 2U);
    if (!limited.record(3U, 30U, 1.0) ||
        !limited.record(3U, 31U, 1.0) ||
        limited.record(3U, 32U, 1.0) ||
        limited.dropped_samples() != 1U) {
        return 8;
    }

    // CSV output is deterministic in schema and reports data.
    std::ostringstream csv;
    if (!profiler.export_csv(csv) ||
        csv.str().find("graph_id,node_id,calls,failures") != 0U ||
        csv.str().find("1,10,2,1") == std::string::npos) {
        return 9;
    }

    // Per-graph reset preserves other graphs and drop statistics.
    profiler.reset(1U);
    if (profiler.summary(1U).node_count != 0U ||
        profiler.summary(2U).node_count != 1U ||
        profiler.dropped_samples() != 1U) {
        return 10;
    }

    // Full reset clears profiles and dropped-sample statistics.
    profiler.reset();
    if (profiler.summary().node_count != 0U ||
        profiler.dropped_samples() != 0U ||
        profiler.max_profiles() != 2U ||
        profiler.ema_alpha() != 0.5) {
        return 11;
    }

    // Zero-capacity profiler safely rejects every new profile.
    BlueprintProfiler disabled(0.2, 0U);
    if (disabled.record(1U, 1U, 1.0) ||
        disabled.dropped_samples() != 1U ||
        !disabled.snapshot().empty()) {
        return 12;
    }

    return 0;
}
