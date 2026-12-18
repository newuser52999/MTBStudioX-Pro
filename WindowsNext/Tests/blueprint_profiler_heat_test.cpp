// Blueprint Studio node heat map and CSV export (blueprint_profiler_heat.hpp).
#include "../Source/Core/blueprint_profiler_heat.hpp"

#include <cassert>
#include <cstdio>
#include <limits>
#include <string>
#include <vector>

using namespace mtb::blueprint;

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::printf("FAIL line %d: %s\n", __LINE__, #cond); ++failures; } } while (0)

static NodeProfile prof(NodeId n, std::uint64_t calls, double total, double mean, double max, std::uint64_t fails = 0)
{
    NodeProfile p;
    p.graph_id = 1; p.node_id = n; p.calls = calls; p.failures = fails;
    p.total_ms = total; p.mean_ms = mean; p.max_ms = max; p.min_ms = 0;
    return p;
}

static const NodeHeat* find(const std::vector<NodeHeat>& v, NodeId n)
{
    for (const auto& h : v) if (h.node_id == n) return &h;
    return nullptr;
}

int main()
{
    // 1. Empty snapshot: empty map.
    CHECK(compute_node_heat({}).empty());

    // 2. Hottest node is 1, others relative, ordered by node id.
    {
        const std::vector<NodeProfile> v{prof(30, 4, 2.0, 0.5, 1.0), prof(10, 2, 8.0, 4.0, 6.0), prof(20, 1, 4.0, 4.0, 4.0)};
        const auto h = compute_node_heat(v);
        CHECK(h.size() == 3);
        CHECK(h[0].node_id == 10 && h[1].node_id == 20 && h[2].node_id == 30);
        CHECK(h[0].heat == 1.0f);
        CHECK(h[1].heat == 0.5f);
        CHECK(h[2].heat == 0.25f);
        // Other metrics pick other hot nodes.
        const auto calls = compute_node_heat(v, HeatMetric::Calls);
        CHECK(find(calls, 30)->heat == 1.0f && find(calls, 10)->heat == 0.5f);
        const auto mean = compute_node_heat(v, HeatMetric::MeanMs);
        CHECK(find(mean, 10)->heat == 1.0f && find(mean, 20)->heat == 1.0f && find(mean, 30)->heat == 0.125f);
        const auto mx = compute_node_heat(v, HeatMetric::MaxMs);
        CHECK(find(mx, 10)->heat == 1.0f && find(mx, 30)->heat > 0.16f && find(mx, 30)->heat < 0.17f);
    }

    // 3. Bad timings count as 0 and never poison the map.
    {
        const double nan = std::numeric_limits<double>::quiet_NaN();
        const double inf = std::numeric_limits<double>::infinity();
        const std::vector<NodeProfile> v{prof(1, 1, nan, nan, nan), prof(2, 1, inf, inf, inf), prof(3, 1, -5, -5, -5), prof(4, 1, 2, 2, 2)};
        const auto h = compute_node_heat(v);
        CHECK(h.size() == 4);
        CHECK(find(h, 1)->heat == 0 && find(h, 1)->value == 0);
        CHECK(find(h, 2)->heat == 0);
        CHECK(find(h, 3)->heat == 0);
        CHECK(find(h, 4)->heat == 1.0f);
        for (const auto& x : h) CHECK(x.heat >= 0 && x.heat <= 1);
    }

    // 4. All-zero graph: nothing is hot (no divide by zero).
    {
        const auto h = compute_node_heat({prof(1, 3, 0, 0, 0), prof(2, 0, 5, 5, 5)});
        CHECK(find(h, 1)->heat == 0 && find(h, 2)->heat == 0);   // node 2 never ran: ignored
    }

    // 5. Failures flagged independently of heat; node id 0 skipped.
    {
        const auto h = compute_node_heat({prof(1, 10, 0.001, 0.0001, 0.001, 1), prof(2, 10, 9, 0.9, 1), prof(0, 5, 100, 20, 20)});
        CHECK(h.size() == 2);
        CHECK(find(h, 1)->failing && !find(h, 2)->failing);
        CHECK(find(h, 2)->heat == 1.0f);   // node 0 did not become the hottest
    }

    // 6. Colour ramp end points, midpoint, clamping and NaN.
    {
        CHECK((heat_colour(0) == HeatColour{59, 130, 246}));
        CHECK((heat_colour(0.5f) == HeatColour{251, 191, 36}));
        CHECK((heat_colour(1) == HeatColour{239, 68, 68}));
        CHECK(heat_colour(-3) == heat_colour(0));
        CHECK(heat_colour(7) == heat_colour(1));
        CHECK(heat_colour(std::numeric_limits<float>::quiet_NaN()) == heat_colour(0));
        CHECK(heat_colour(std::numeric_limits<float>::infinity()) == heat_colour(0));
        const auto q = heat_colour(0.25f);   // halfway blue -> amber
        CHECK(q.r == 155 && q.g == 161 && q.b == 141);
        // Red rises monotonically up to amber; green falls after it.
        int last_r = -1;
        for (int i = 0; i <= 50; ++i) { const auto c = heat_colour(float(i) / 100.0f); CHECK(c.r >= last_r); last_r = c.r; }
        int last_g = 256;
        for (int i = 50; i <= 100; ++i) { const auto c = heat_colour(float(i) / 100.0f); CHECK(c.g <= last_g); last_g = c.g; }
    }

    // 7. Through the real profiler: snapshot -> heat, and CSV for one graph only.
    {
        BlueprintProfiler profiler;
        CHECK(profiler.record(7, 100, 1.0));
        CHECK(profiler.record(7, 100, 3.0));
        CHECK(profiler.record(7, 200, 1.0, true));
        CHECK(profiler.record(8, 300, 50.0));   // another graph
        CHECK(!profiler.record(7, 400, std::numeric_limits<double>::quiet_NaN()));
        const auto h = compute_node_heat(profiler.snapshot(7));
        CHECK(h.size() == 2);
        CHECK(find(h, 100)->heat == 1.0f);
        CHECK(find(h, 200)->heat == 0.25f && find(h, 200)->failing);
        CHECK(!find(h, 300));
        const std::string csv = profile_csv(profiler, 7);
        CHECK(csv.rfind("graph_id,node_id,calls,failures,total_ms", 0) == 0);
        std::size_t lines = 0;
        for (char c : csv) lines += c == '\n';
        CHECK(lines == 3);   // header + nodes 100 and 200
        CHECK(csv.find("\n7,100,2,0,") != std::string::npos);
        CHECK(csv.find("\n7,200,1,1,") != std::string::npos);
        CHECK(csv.find("300") == std::string::npos);
        // Empty graph: header only.
        const std::string empty = profile_csv(profiler, 99);
        CHECK(empty.find('\n') == empty.size() - 1);
    }

    if (failures) { std::printf("blueprint_profiler_heat_test: %d failure(s)\n", failures); return 1; }
    std::printf("blueprint_profiler_heat_test: all passed\n");
    return 0;
}
