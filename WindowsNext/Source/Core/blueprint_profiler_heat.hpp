#pragma once
// Node heat map for Blueprint Studio: turns a BlueprintProfiler snapshot into a
// 0..1 "heat" per node (relative to the hottest node of the graph) and a
// colour ramp the canvas paints on each node. Pure and portable; the editor
// only draws what this returns.
//
// Rules:
// - Heat is value / largest value for the chosen metric, so the hottest node
//   is 1 and a node that never ran is 0.
// - Non-finite or negative timings (a clock glitch, a corrupt sample) count as
//   0 and can never make a node look hot or turn the whole map NaN.
// - A graph where every value is 0 has no hot node: every heat is 0.
// - Output is ordered by node id so the result does not depend on the order
//   the profiler returned.
// - `failing` is set for any node with at least one failed call, whatever its
//   heat, so the canvas can mark it separately.

#include "blueprint_profiler.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <ostream>
#include <sstream>
#include <string>
#include <vector>

namespace mtb::blueprint {

enum class HeatMetric : std::uint8_t { TotalMs, MeanMs, MaxMs, Calls };

struct NodeHeat {
    NodeId node_id = 0;
    double value = 0;      // the metric used, after cleaning
    float heat = 0;        // 0 (cold) .. 1 (hottest node)
    bool failing = false;
};

struct HeatColour {
    std::uint8_t r = 0, g = 0, b = 0;
    friend bool operator==(const HeatColour&, const HeatColour&) = default;
};

[[nodiscard]] inline double heat_metric_value(const NodeProfile& p, HeatMetric m) noexcept
{
    double v = 0;
    switch (m) {
        case HeatMetric::TotalMs: v = p.total_ms; break;
        case HeatMetric::MeanMs: v = p.mean_ms; break;
        case HeatMetric::MaxMs: v = p.max_ms; break;
        case HeatMetric::Calls: v = static_cast<double>(p.calls); break;
    }
    if (p.calls == 0 || !std::isfinite(v) || v < 0) return 0;
    return v;
}

[[nodiscard]] inline std::vector<NodeHeat> compute_node_heat(
    const std::vector<NodeProfile>& profiles, HeatMetric metric = HeatMetric::TotalMs)
{
    std::vector<NodeHeat> out;
    out.reserve(profiles.size());
    double hottest = 0;
    for (const auto& p : profiles) {
        if (p.node_id == 0) continue;   // not a node (graph-level sample)
        NodeHeat h;
        h.node_id = p.node_id;
        h.value = heat_metric_value(p, metric);
        h.failing = p.failures > 0;
        hottest = std::max(hottest, h.value);
        out.push_back(h);
    }
    for (auto& h : out) {
        const double r = hottest > 0 ? h.value / hottest : 0.0;
        h.heat = static_cast<float>(std::clamp(r, 0.0, 1.0));
    }
    std::sort(out.begin(), out.end(), [](const NodeHeat& a, const NodeHeat& b) { return a.node_id < b.node_id; });
    return out;
}

// Cold blue (0) -> amber (0.5) -> red (1). NaN and out-of-range input clamp.
[[nodiscard]] inline HeatColour heat_colour(float heat) noexcept
{
    float t = std::isfinite(heat) ? std::clamp(heat, 0.0f, 1.0f) : 0.0f;
    struct Stop { float r, g, b; };
    constexpr Stop cold{59, 130, 246}, warm{251, 191, 36}, hot{239, 68, 68};
    const Stop& a = t < 0.5f ? cold : warm;
    const Stop& b = t < 0.5f ? warm : hot;
    const float f = t < 0.5f ? t * 2.0f : (t - 0.5f) * 2.0f;
    auto mix = [f](float x, float y) {
        return static_cast<std::uint8_t>(std::lround(x + (y - x) * f));
    };
    return {mix(a.r, b.r), mix(a.g, b.g), mix(a.b, b.b)};
}

// The profiler's CSV for one graph as text, for the editor's Export button.
[[nodiscard]] inline std::string profile_csv(const BlueprintProfiler& profiler, GraphId graph)
{
    std::ostringstream out;
    (void)profiler.export_csv(out, graph);
    return out.str();
}

} // namespace mtb::blueprint
