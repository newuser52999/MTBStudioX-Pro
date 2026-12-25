#include "../Source/Core/blueprint_execution_hooks.hpp"
#include "../Source/Core/blueprint_profiler.hpp"

#include <array>
#include <chrono>
#include <cstdlib>
#include <limits>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

using namespace mtb::blueprint;

static_assert(
    node_sort_by_name(NodeSortBy::FailureRateDescending) ==
    "FailureRateDescending");

static_assert(
    node_execution_status_name(NodeExecutionStatus::NodeFailed) ==
    "NodeFailed");

int main()
{
    // 1. Existing record / batch / Scope / summary / CSV behavior.
    BlueprintProfiler profiler(0.5);

    const std::array<NodeTimingSample, 2> batch{{
        {1U, 20U, 1.5, false},
        {1U, 21U, 2.5, true}
    }};

    if (profiler.record_batch(batch) != 2U) {
        return EXIT_FAILURE;
    }

    if (!profiler.record(1U, 10U, 2.0) ||
        !profiler.record(1U, 10U, 4.0, true) ||
        profiler.record(1U, 10U, std::numeric_limits<double>::quiet_NaN()) ||
        profiler.record(0U, 10U, 1.0) ||
        profiler.record(1U, 0U, 1.0) ||
        profiler.record(1U, 11U, -1.0)) {
        return EXIT_FAILURE;
    }

    NodeProfile p;
    if (!profiler.find(1U, 10U, p) ||
        p.calls != 2U ||
        p.failures != 1U ||
        p.total_ms != 6.0 ||
        p.min_ms != 2.0 ||
        p.max_ms != 4.0 ||
        p.mean_ms != 3.0 ||
        p.ema_ms != 3.0 ||
        p.failure_rate_percent() != 50.0) {
        return EXIT_FAILURE;
    }

    bool failed = false;
    {
        auto scope = profiler.measure(1U, 12U, failed);
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
        failed = true;
    }

    if (!profiler.find(1U, 12U, p) ||
        p.calls != 1U ||
        p.failures != 1U) {
        return EXIT_FAILURE;
    }

    const auto sum_1 = profiler.summary(1U);
    if (sum_1.node_count != 4U ||
        sum_1.total_calls != 5U ||
        sum_1.total_failures != 3U ||
        sum_1.slowest_node.calls == 0U) {
        return EXIT_FAILURE;
    }

    // 2. Sorting metrics, top-N limits, and multi-graph summaries.
    (void)profiler.record(2U, 30U, 10.0);

    const auto top2 = profiler.slowest_nodes(1U, 2U);
    if (top2.size() != 2U ||
        top2.front().total_ms < top2.back().total_ms) {
        return EXIT_FAILURE;
    }

    const auto by_fail_rate = profiler.snapshot(
        1U, NodeSortBy::FailureRateDescending, 2U);
    if (by_fail_rate.size() != 2U ||
        by_fail_rate.front().failure_rate_percent() < 99.0) {
        return EXIT_FAILURE;
    }

    const auto graphs = profiler.graph_summaries();
    if (graphs.size() != 2U ||
        graphs.front().summary.total_time_ms <
            graphs.back().summary.total_time_ms ||
        graphs.front().graph_id == graphs.back().graph_id) {
        return EXIT_FAILURE;
    }

    // A measured scope includes scheduler delays. Compare exact identities
    // on fixed samples, including a tie and a change of leader.
    BlueprintProfiler fixed;
    if (fixed.record_batch(batch) != 2U ||
        !fixed.record(1U, 10U, 6.0) || !fixed.record(2U, 30U, 10.0)) {
        return EXIT_FAILURE;
    }
    const auto ranked = fixed.slowest_nodes(1U, 2U);
    const auto tied = fixed.graph_summaries();
    if (fixed.summary(1U).slowest_node.node_id != 10U ||
        ranked.size() != 2U || ranked[0].node_id != 10U ||
        ranked[1].node_id != 21U ||
        tied.size() != 2U || tied[0].graph_id != 1U || tied[1].graph_id != 2U ||
        tied[0].summary.total_time_ms != 10.0 ||
        tied[1].summary.total_time_ms != 10.0 ||
        !fixed.record(2U, 30U, 0.5)) {
        return EXIT_FAILURE;
    }
    const auto reordered = fixed.graph_summaries();
    if (reordered.size() != 2U || reordered[0].graph_id != 2U ||
        reordered[0].summary.total_time_ms != 10.5 ||
        reordered[1].graph_id != 1U) {
        return EXIT_FAILURE;
    }

    // 3. Frame-time & resource monitoring + bounded history.
    for (int i = 1; i <= 10; ++i) {
        if (!profiler.record_frame_time(
                static_cast<double>(i),
                static_cast<double>(i) * 0.5,
                1U,
                4U)) {
            return EXIT_FAILURE;
        }
    }

    {
        auto fscope = profiler.measure_frame(2U, 3U);
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
        fscope.set_executed_nodes(5U);
    }

    const auto fsum = profiler.frame_summary(1U);
    if (fsum.sample_count != 10U ||
        fsum.min_frame_ms != 1.0 ||
        fsum.max_frame_ms != 10.0 ||
        fsum.p95_frame_ms != 10.0 ||
        fsum.average_fps <= 0.0) {
        return EXIT_FAILURE;
    }

    if (!profiler.record_resource_usage(ResourceUsageSample{
            100U, 42.5, 64ULL * 1024U * 1024U,
            32ULL * 1024U * 1024U, 1024U * 1024U, 8U}) ||
        profiler.record_resource_usage(ResourceUsageSample{
            200U, 150.0, 0U, 0U, 0U, 0U})) {
        return EXIT_FAILURE;
    }

    const auto res = profiler.latest_resource_usage();
    if (!res || res->cpu_utilization_percent != 42.5) {
        return EXIT_FAILURE;
    }

    // 4. Diagnostics workspace + CSV & JSON export.
    const auto diag = profiler.diagnostics_snapshot(1U, 3U);
    if (diag.slowest_nodes.size() != 3U ||
        diag.frame_history_count != 11U ||
        diag.resource_history_count != 1U ||
        diag.estimated_memory_bytes == 0U) {
        return EXIT_FAILURE;
    }

    std::ostringstream csv;
    if (!profiler.export_csv(csv, 1U) ||
        csv.str().find("graph_id,node_id,calls") != 0 ||
        csv.str().find("1,10,2,1") == std::string::npos) {
        return EXIT_FAILURE;
    }

    std::ostringstream frame_csv;
    if (!profiler.export_frame_csv(frame_csv, 1U) ||
        frame_csv.str().find("frame_index,timestamp_ns") != 0) {
        return EXIT_FAILURE;
    }

    std::ostringstream json;
    if (!profiler.export_json(json, 1U, 8U) ||
        json.str().find("\"summary\"") == std::string::npos ||
        json.str().find("\"frame_history\"") == std::string::npos ||
        json.str().find("\"node_history\"") == std::string::npos) {
        return EXIT_FAILURE;
    }

    // 5. Configurable overhead controls & bounded capacity.
    ProfilerOptions opts;
    opts.max_profiles = 2U;
    opts.max_node_history = 2U;
    opts.max_frame_history = 2U;
    opts.max_resource_history = 2U;
    opts.sample_stride = 2U;

    BlueprintProfiler bounded(opts);
    for (int i = 0; i < 4; ++i) {
        auto s = bounded.measure(5U, 1U);
        (void)s;
    }

    if (!bounded.find(5U, 1U, p) || p.calls != 2U) {
        return EXIT_FAILURE;
    }

    bounded.set_enabled(false);
    if (bounded.record(5U, 2U, 1.0)) {
        return EXIT_FAILURE;
    }

    bounded.set_enabled(true);
    (void)bounded.record(5U, 2U, 1.0);
    if (bounded.record(5U, 3U, 1.0) ||
        bounded.dropped_samples() != 1U ||
        bounded.node_history().size() > 2U) {
        return EXIT_FAILURE;
    }

    // 6. Selective & full reset + ExecutionHooks integration.
    profiler.reset(1U);
    if (!profiler.snapshot(1U).empty() ||
        profiler.snapshot().empty()) {
        return EXIT_FAILURE;
    }
    profiler.reset();
    if (!profiler.snapshot().empty()) {
        return EXIT_FAILURE;
    }

    BlueprintExecutionHooks hooks;
    const auto status = hooks.execute_node(
        7U, 70U, []() -> bool { return true; });
    if (status != NodeExecutionStatus::Executed ||
        hooks.profiler().diagnostics_snapshot(7U)
            .overall_summary.total_calls != 1U) {
        return EXIT_FAILURE;
    }

    return EXIT_SUCCESS;
}
