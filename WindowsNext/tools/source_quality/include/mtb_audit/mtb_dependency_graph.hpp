#pragma once
// Section 4: dependency graph.
//
// Builds a compressed (CSR) graph of resolved internal includes and reports:
//   graph.cycle          include cycles (strongly connected components)
//   graph.heavy_unit     source files that pull in the most header text
//   graph.wide_impact    headers whose change rebuilds the most files
// Cycles where every file is guarded are order-dependent rather than infinite,
// and are reported as advisory; a cycle through an unguarded file is an error.
// Costs computed through a file with an unresolved include are marked
// incomplete instead of being shown as exact.
#include "mtb_include_analyzer.hpp"

namespace mtb::audit::graph {

struct Graph {
    std::vector<std::uint32_t> offsets;   // size nodes+1
    std::vector<std::uint32_t> targets;
    std::vector<bool> conditional;        // per edge
    [[nodiscard]] std::size_t nodes() const noexcept { return offsets.empty() ? 0 : offsets.size() - 1; }
    // Checks the arrays describe a valid graph before anything walks them.
    [[nodiscard]] bool valid() const noexcept {
        if (offsets.empty() || offsets.front() != 0 || offsets.back() != targets.size() || conditional.size() != targets.size())
            return false;
        for (std::size_t i = 1; i < offsets.size(); ++i) if (offsets[i] < offsets[i - 1]) return false;
        for (auto t : targets) if (t >= nodes()) return false;
        return true;
    }
};

inline bool build(const includes::Model& m, std::size_t node_count, Graph& g) {
    g = {};
    std::vector<std::vector<std::pair<std::uint32_t, bool>>> adj(node_count);
    for (const auto& inc : m.includes)
        if (inc.resolved && inc.file < node_count && inc.target < node_count)
            adj[inc.file].push_back({inc.target, !inc.condition.empty()});
    g.offsets.reserve(node_count + 1);
    g.offsets.push_back(0);
    for (auto& a : adj) {
        std::sort(a.begin(), a.end());
        a.erase(std::unique(a.begin(), a.end(), [](auto& x, auto& y) { return x.first == y.first; }), a.end());
        for (auto& [t, c] : a) { g.targets.push_back(t); g.conditional.push_back(c); }
        std::uint32_t off = 0;
        if (!to_index(g.targets.size(), off)) return false;
        g.offsets.push_back(off);
    }
    return g.valid();
}

// Tarjan's algorithm without recursion (deep include chains cannot overflow the stack).
inline std::vector<std::vector<std::uint32_t>> cycles(const Graph& g) {
    const auto n = g.nodes();
    constexpr std::uint32_t unset = 0xFFFFFFFFu;
    std::vector<std::uint32_t> idx(n, unset), low(n, 0);
    std::vector<bool> on(n, false);
    std::vector<std::uint32_t> st;
    std::vector<std::pair<std::uint32_t, std::uint32_t>> call;   // node, next edge
    std::vector<std::vector<std::uint32_t>> out;
    std::uint32_t counter = 0;
    for (std::uint32_t s = 0; s < n; ++s) {
        if (idx[s] != unset) continue;
        call.push_back({s, g.offsets[s]});
        idx[s] = low[s] = counter++; st.push_back(s); on[s] = true;
        while (!call.empty()) {
            auto& [v, e] = call.back();
            if (e < g.offsets[v + 1]) {
                const auto w = g.targets[e++];
                if (idx[w] == unset) {
                    idx[w] = low[w] = counter++; st.push_back(w); on[w] = true;
                    call.push_back({w, g.offsets[w]});
                } else if (on[w]) {
                    low[v] = std::min(low[v], idx[w]);
                }
                continue;
            }
            const auto done = v;
            call.pop_back();
            if (!call.empty()) low[call.back().first] = std::min(low[call.back().first], low[done]);
            if (low[done] == idx[done]) {
                std::vector<std::uint32_t> comp;
                std::uint32_t w;
                do { w = st.back(); st.pop_back(); on[w] = false; comp.push_back(w); } while (w != done);
                bool self = false;
                for (auto e2 = g.offsets[done]; e2 < g.offsets[done + 1]; ++e2) if (g.targets[e2] == done) self = true;
                if (comp.size() > 1 || self) { std::sort(comp.begin(), comp.end()); out.push_back(std::move(comp)); }
            }
        }
    }
    return out;
}

struct Reach { std::uint32_t files = 0; std::uint64_t bytes = 0; bool incomplete = false; bool overflowed = false; };

// Everything `start` pulls in (not counting itself).
inline Reach reach(const Graph& g, std::uint32_t start, const std::vector<std::uint64_t>& bytes,
                   const std::vector<bool>& unresolved, std::vector<std::uint32_t>& mark, std::uint32_t stamp) {
    Reach r;
    Counter total;
    std::vector<std::uint32_t> todo{start};
    mark[start] = stamp;
    r.incomplete = unresolved[start];
    while (!todo.empty()) {
        const auto v = todo.back(); todo.pop_back();
        for (auto e = g.offsets[v]; e < g.offsets[v + 1]; ++e) {
            const auto w = g.targets[e];
            if (mark[w] == stamp) continue;
            mark[w] = stamp;
            ++r.files;
            total.add(bytes[w]);
            if (unresolved[w]) r.incomplete = true;
            todo.push_back(w);
        }
    }
    r.bytes = total.value;
    r.overflowed = total.overflowed;
    return r;
}

struct Options { std::size_t report_top = 15; };

inline SectionResult run(const LexedSet& lexed, const includes::Model& m, const Options& opt = {}) {
    SectionResult out;
    out.section = "graph";
    const auto& set = *lexed.sources;
    Graph g;
    if (!build(m, set.size(), g)) {
        out.status = RunStatus::Failed;
        out.status_reason = "include graph larger than 32-bit indexes allow";
        return out;
    }
    for (const auto& comp : cycles(g)) {
        bool all_guarded = true, any_unconditional = false;
        std::string files;
        for (auto v : comp) {
            if (!m.guarded[v]) all_guarded = false;
            if (files.size() < 400) files += (files.empty() ? "" : ", ") + set[v].path;
            for (auto e = g.offsets[v]; e < g.offsets[v + 1]; ++e)
                if (std::binary_search(comp.begin(), comp.end(), g.targets[e]) && !g.conditional[e]) any_unconditional = true;
        }
        out.findings.add({"graph", "graph.cycle", all_guarded ? Severity::Advisory : Severity::Error, Confidence::Verified,
                          set[comp.front()].path, 1,
                          std::string(all_guarded ? "Guarded include cycle (" : "Include cycle through an unguarded file (") +
                              std::to_string(comp.size()) + " files" + (any_unconditional ? "" : ", only under #if") + ")",
                          files});
    }
    std::vector<std::uint64_t> bytes(set.size());
    for (std::size_t i = 0; i < set.size(); ++i) bytes[i] = set[i].text.size();
    std::vector<std::uint32_t> mark(set.size(), 0);
    std::vector<Reach> forward(set.size());
    std::vector<std::uint32_t> impact(set.size(), 0);
    for (std::uint32_t v = 0; v < set.size(); ++v) {
        forward[v] = reach(g, v, bytes, m.has_unresolved, mark, v + 1);
        // v is rebuilt whenever any file it reaches changes.
        for (std::uint32_t w = 0; w < set.size(); ++w) if (w != v && mark[w] == v + 1) ++impact[w];
    }
    std::vector<std::uint32_t> units;
    for (std::uint32_t v = 0; v < set.size(); ++v) if (!set[v].is_header() && !set[v].path.ends_with(".hlsl")) units.push_back(v);
    std::sort(units.begin(), units.end(), [&](auto a, auto b) { return forward[a].bytes > forward[b].bytes; });
    for (std::size_t k = 0; k < units.size() && k < opt.report_top; ++k) {
        const auto v = units[k];
        out.findings.add({"graph", "graph.heavy_unit", Severity::Info, Confidence::Verified, set[v].path, 1,
                          "Compiles " + std::to_string(forward[v].bytes / 1024) + " KiB of project headers from " +
                              std::to_string(forward[v].files) + " files" + (forward[v].incomplete ? " (incomplete: unresolved include)" : ""),
                          {}});
    }
    std::vector<std::uint32_t> headers;
    for (std::uint32_t v = 0; v < set.size(); ++v) if (set[v].is_header()) headers.push_back(v);
    std::sort(headers.begin(), headers.end(), [&](auto a, auto b) {
        return std::uint64_t(impact[a]) * bytes[a] > std::uint64_t(impact[b]) * bytes[b];
    });
    for (std::size_t k = 0; k < headers.size() && k < opt.report_top; ++k) {
        const auto v = headers[k];
        out.findings.add({"graph", "graph.wide_impact", Severity::Info, Confidence::Verified, set[v].path, 1,
                          "Changing it rebuilds " + std::to_string(impact[v]) + " files (" + std::to_string(bytes[v] / 1024) +
                              " KiB parsed in each)", {}});
    }
    Counter edges;
    edges.add(g.targets.size());
    out.metric("nodes", g.nodes());
    out.metric("edges", edges.value);
    std::uint64_t worst = 0;
    for (auto v : units) worst = std::max(worst, forward[v].bytes);
    out.metric("largest_unit_header_bytes", worst);
    out.status = RunStatus::Complete;
    return out;
}

} // namespace mtb::audit::graph
