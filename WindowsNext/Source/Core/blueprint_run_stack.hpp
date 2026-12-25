#pragma once
// Blueprint Studio run stack (Qt-free): where execution of a graph is and how
// it got there, for the debugger's "Run stack" tab.
//
// Graphs have no functions, so the useful "call stack" is:
// - the node execution is held before (or the node that faulted),
// - the nodes queued after it, in the order they will run, each with the
//   execution output that queued it ("after #3, exec pin 2", or "event"),
// - the execution nodes that already ran in this tick, newest first.
//
// build_run_stack() takes a snapshot of plain data, so it is tested without an
// executor; snapshot_run_stack() reads one from a GraphExecutor.
// describe_run_row() gives one line of text; node names come from a callback
// and are cut to valid UTF-8.
#include "blueprint_executor.hpp"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace mtb::blueprint {

struct RunStackSnapshot {
    GraphRunState state = GraphRunState::Idle;
    NodeId paused_at = 0;
    ExecutionError error;
    std::vector<PendingWork> queue;   // next first
    std::vector<NodeId> path;         // oldest first
    std::uint64_t path_dropped = 0;
};

enum class RunRowKind : std::uint8_t { Faulted, Held, Next, Queued, Ran, More };

struct RunStackRow {
    RunRowKind kind = RunRowKind::Queued;
    NodeId node = 0;
    NodeId from = 0;          // Held/Next/Queued: the node whose output queued it (0: event)
    PinId via = 0;
    std::uint64_t count = 0;  // More: rows not shown
};

struct RunStackView {
    std::vector<RunStackRow> rows;
    [[nodiscard]] bool empty() const noexcept { return rows.empty(); }
};

[[nodiscard]] inline RunStackSnapshot snapshot_run_stack(const GraphExecutor& ex, GraphId graph)
{
    RunStackSnapshot s;
    s.state = ex.state(graph);
    s.paused_at = ex.paused_at(graph);
    s.error = ex.error(graph);
    s.queue = ex.run_queue(graph);
    s.path = ex.recent_path(graph);
    s.path_dropped = ex.path_dropped(graph);
    return s;
}

// At most `max_queued` waiting nodes and `max_ran` run nodes are listed; the
// rest are summed up in a More row after each part.
[[nodiscard]] inline RunStackView build_run_stack(const RunStackSnapshot& s, std::size_t max_queued = 50, std::size_t max_ran = 32)
{
    RunStackView v;
    const bool faulted = s.state == GraphRunState::Faulted;
    if (faulted && s.error.node != 0) {
        RunStackRow r; r.kind = RunRowKind::Faulted; r.node = s.error.node;
        v.rows.push_back(r);
    }
    // A stopped or faulted graph has nothing waiting (stop discards it).
    if (!faulted && s.state != GraphRunState::Stopped) {
        const bool held = s.state == GraphRunState::Paused && s.paused_at != 0;
        std::size_t shown = 0;
        for (std::size_t i = 0; i < s.queue.size(); ++i) {
            if (shown == max_queued) {
                RunStackRow more; more.kind = RunRowKind::More; more.count = s.queue.size() - i;
                v.rows.push_back(more);
                break;
            }
            const auto& w = s.queue[i];
            RunStackRow r;
            r.kind = i == 0 ? (held && w.node == s.paused_at ? RunRowKind::Held : RunRowKind::Next) : RunRowKind::Queued;
            r.node = w.node; r.from = w.from; r.via = w.via;
            v.rows.push_back(r);
            ++shown;
        }
    }
    std::size_t shown = 0;
    for (std::size_t i = s.path.size(); i-- > 0;) {
        if (shown == max_ran) {
            RunStackRow more; more.kind = RunRowKind::More; more.count = static_cast<std::uint64_t>(i + 1) + s.path_dropped;
            v.rows.push_back(more);
            return v;
        }
        RunStackRow r; r.kind = RunRowKind::Ran; r.node = s.path[i];
        v.rows.push_back(r);
        ++shown;
    }
    if (s.path_dropped != 0) {
        RunStackRow more; more.kind = RunRowKind::More; more.count = s.path_dropped;
        v.rows.push_back(more);
    }
    return v;
}

namespace detail {
// Keeps whole UTF-8 sequences, at most `limit` bytes; bad bytes become '?',
// control characters spaces.
inline std::string clean_name(const std::string& in, std::size_t limit = 48)
{
    std::string out;
    std::size_t i = 0;
    while (i < in.size()) {
        const auto c = static_cast<unsigned char>(in[i]);
        std::size_t len = c < 0x80 ? 1 : (c >> 5) == 0x6 ? 2 : (c >> 4) == 0xE ? 3 : (c >> 3) == 0x1E ? 4 : 0;
        bool ok = len != 0 && i + len <= in.size();
        for (std::size_t k = 1; ok && k < len; ++k) ok = (static_cast<unsigned char>(in[i + k]) & 0xC0) == 0x80;
        if (ok && len == 2 && c < 0xC2) ok = false;   // overlong
        if (!ok) len = 1;
        if (out.size() + len > limit) { out += "..."; return out; }
        if (!ok) out += '?';
        else if (len == 1 && (c < 0x20 || c == 0x7F)) out += ' ';
        else out.append(in, i, len);
        i += len;
    }
    return out;
}
} // namespace detail

using NodeNameFn = std::function<std::string(NodeId)>;

// "#4 Print", or "#4" when there is no name.
[[nodiscard]] inline std::string run_node_label(NodeId node, const NodeNameFn& name_of)
{
    std::string label = "#" + std::to_string(node);
    if (name_of) {
        const std::string n = detail::clean_name(name_of(node));
        if (!n.empty()) label += " " + n;
    }
    return label;
}

[[nodiscard]] inline std::string describe_run_row(const RunStackRow& r, const NodeNameFn& name_of)
{
    const auto origin = [&]() -> std::string {
        if (r.from == 0) return " (event)";
        return " (after " + run_node_label(r.from, name_of) + ", exec pin " + std::to_string(r.via) + ")";
    };
    switch (r.kind) {
    case RunRowKind::Faulted: return "Faulted at " + run_node_label(r.node, name_of);
    case RunRowKind::Held: return "Held before " + run_node_label(r.node, name_of) + origin();
    case RunRowKind::Next: return "Next " + run_node_label(r.node, name_of) + origin();
    case RunRowKind::Queued: return "Then " + run_node_label(r.node, name_of) + origin();
    case RunRowKind::Ran: return "Ran " + run_node_label(r.node, name_of);
    case RunRowKind::More: return "... " + std::to_string(r.count) + " more";
    }
    return {};
}

} // namespace mtb::blueprint
