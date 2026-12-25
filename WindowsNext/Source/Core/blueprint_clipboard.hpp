#pragma once
// Copy and paste for Blueprint Studio graph editing.
//
// copy_fragment() takes the chosen nodes of a graph and the wires that run
// between them (wires to nodes left behind are not copied, as in other node
// editors). paste_fragment() adds a fragment to a graph under fresh node ids
// and returns old id -> new id, so the editor can carry its own layout
// (positions, constant values) across. Pin ids are local to a node and stay as
// they are.
//
// A paste either happens whole or not at all: it is refused, with the graph
// untouched, when the fragment is empty or damaged, when there are no ids left
// above the graph's highest id, when the result would pass a node or wire
// limit, or when the result would not validate. This header has no Qt.
#include "blueprint_graph_document.hpp"
#include <algorithm>
#include <cstddef>
#include <limits>
#include <optional>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace mtb::blueprint {

struct GraphFragment {
    std::vector<GraphNode> nodes;              // in the source graph's order
    std::vector<GraphConnection> connections;  // only between those nodes

    [[nodiscard]] bool empty() const noexcept { return nodes.empty(); }
};

using NodeIdMap = std::vector<std::pair<NodeId, NodeId>>;  // old -> new, fragment order

// Ids not in the graph are ignored; an id named twice is copied once.
[[nodiscard]] inline GraphFragment copy_fragment(
    const GraphDocument& graph, const std::vector<NodeId>& ids)
{
    GraphFragment out;
    const std::unordered_set<NodeId> chosen(ids.begin(), ids.end());
    std::unordered_set<NodeId> taken;
    for (const auto& node : graph.nodes) {
        if (chosen.count(node.id) != 0U && taken.insert(node.id).second) {
            out.nodes.push_back(node);
        }
    }
    for (const auto& wire : graph.connections) {
        if (taken.count(wire.from.node_id) != 0U &&
            taken.count(wire.to.node_id) != 0U) {
            out.connections.push_back(wire);
        }
    }
    return out;
}

// The fragment's own nodes, pins and wires are consistent: ids are non-zero
// and unique, and every wire names a node and pin of the fragment.
[[nodiscard]] inline bool fragment_consistent(const GraphFragment& fragment)
{
    std::unordered_map<NodeId, const GraphNode*> by_id;
    for (const auto& node : fragment.nodes) {
        if (node.id == 0U || !by_id.emplace(node.id, &node).second) return false;
    }
    for (const auto& wire : fragment.connections) {
        const auto a = by_id.find(wire.from.node_id);
        const auto b = by_id.find(wire.to.node_id);
        if (a == by_id.end() || b == by_id.end()) return false;
        if (detail::find_pin(*a->second, wire.from.pin_id) == nullptr ||
            detail::find_pin(*b->second, wire.to.pin_id) == nullptr) return false;
    }
    return true;
}

// Returns old -> new ids on success; std::nullopt leaves `graph` unchanged.
[[nodiscard]] inline std::optional<NodeIdMap> paste_fragment(
    GraphDocument& graph, const GraphFragment& fragment,
    const GraphValidationLimits& limits = {})
{
    if (fragment.empty() || !fragment_consistent(fragment)) return std::nullopt;
    if (fragment.nodes.size() > limits.max_nodes ||
        graph.nodes.size() > limits.max_nodes - fragment.nodes.size() ||
        fragment.connections.size() > limits.max_connections ||
        graph.connections.size() > limits.max_connections - fragment.connections.size()) {
        return std::nullopt;
    }
    NodeId highest = 0U;
    for (const auto& node : graph.nodes) highest = (std::max)(highest, node.id);
    if (highest > std::numeric_limits<NodeId>::max() - fragment.nodes.size()) {
        return std::nullopt;  // no fresh ids left above the graph's highest
    }

    NodeIdMap map;
    map.reserve(fragment.nodes.size());
    std::unordered_map<NodeId, NodeId> fresh;
    GraphDocument next = graph;  // built aside so a refusal changes nothing
    next.nodes.reserve(next.nodes.size() + fragment.nodes.size());
    for (const auto& node : fragment.nodes) {
        GraphNode copy = node;
        copy.id = ++highest;
        fresh.emplace(node.id, copy.id);
        map.emplace_back(node.id, copy.id);
        next.nodes.push_back(std::move(copy));
    }
    for (const auto& wire : fragment.connections) {
        GraphConnection copy = wire;
        copy.from.node_id = fresh.at(wire.from.node_id);
        copy.to.node_id = fresh.at(wire.to.node_id);
        next.connections.push_back(copy);
    }
    // Refuse a fragment that would make a graph that was valid invalid (bad
    // pins, wrong-way or mismatched wires). An already invalid graph is not
    // made worse by checking only the new part.
    if (validate_graph(graph, limits).valid()) {
        if (!validate_graph(next, limits).valid()) return std::nullopt;
    }
    else {
        GraphDocument part;
        part.schema_version = current_graph_schema_version;
        part.id = graph.id ? graph.id : 1U;
        part.nodes.assign(next.nodes.end() - static_cast<std::ptrdiff_t>(fragment.nodes.size()), next.nodes.end());
        part.connections.assign(next.connections.end() - static_cast<std::ptrdiff_t>(fragment.connections.size()), next.connections.end());
        if (!validate_graph(part, limits).valid()) return std::nullopt;
    }
    graph = std::move(next);
    return map;
}

} // namespace mtb::blueprint
