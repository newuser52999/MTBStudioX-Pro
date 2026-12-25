#pragma once
// Blueprint Studio multi-node selection (Qt-free, so it is tested on its own).
//
// NodeSelection holds the chosen nodes (sorted, no repeats, never id 0) and a
// primary node: the one Find, the properties and the context menu talk about.
// The primary is always one of the chosen nodes, or 0 when nothing is chosen.
//
// Mouse rules, as in most node editors:
//   - press on a node: it alone is chosen, unless it is already chosen, in
//     which case the group stays (so the group can be dragged) and becomes
//     the node alone only if the mouse is let go without moving;
//   - Ctrl+press on a node: add it, or take it out if it was chosen;
//   - press on empty canvas: clear (Ctrl keeps the selection);
//   - box: nodes the box touches replace the selection, or are added with Ctrl.
// remove_nodes() deletes chosen nodes and every wire that touches them.
#include "blueprint_graph_document.hpp"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <unordered_set>
#include <utility>
#include <vector>

namespace mtb::blueprint {

struct SelectionRect {
    double left = 0, top = 0, right = 0, bottom = 0;
};

// Corners in any order. Non-finite input gives an empty box at the origin.
[[nodiscard]] inline SelectionRect selection_box(double x0, double y0, double x1, double y1) noexcept
{
    if (!std::isfinite(x0) || !std::isfinite(y0) || !std::isfinite(x1) || !std::isfinite(y1)) return {};
    return {std::min(x0, x1), std::min(y0, y1), std::max(x0, x1), std::max(y0, y1)};
}

// Touching edges count: a zero-size box on a node's edge picks it.
[[nodiscard]] inline bool boxes_touch(const SelectionRect& a, const SelectionRect& b) noexcept
{
    return a.left <= b.right && b.left <= a.right && a.top <= b.bottom && b.top <= a.bottom;
}

struct NodeBox {
    NodeId id = 0;
    SelectionRect rect;
};

// Ids (sorted, unique, non-zero) of the nodes whose rectangle the box touches.
[[nodiscard]] inline std::vector<NodeId> nodes_in_box(const std::vector<NodeBox>& nodes, const SelectionRect& box)
{
    std::vector<NodeId> out;
    for (const auto& n : nodes)
        if (n.id != 0 && boxes_touch(n.rect, box)) out.push_back(n.id);
    std::sort(out.begin(), out.end());
    out.erase(std::unique(out.begin(), out.end()), out.end());
    return out;
}

class NodeSelection {
public:
    [[nodiscard]] bool empty() const noexcept { return ids_.empty(); }
    [[nodiscard]] std::size_t size() const noexcept { return ids_.size(); }
    [[nodiscard]] NodeId primary() const noexcept { return primary_; }
    [[nodiscard]] const std::vector<NodeId>& ids() const noexcept { return ids_; }
    [[nodiscard]] bool contains(NodeId id) const noexcept
    {
        return id != 0 && std::binary_search(ids_.begin(), ids_.end(), id);
    }

    void clear() noexcept { ids_.clear(); primary_ = 0; pending_ = 0; }

    // Only this node (0 clears).
    void set_only(NodeId id)
    {
        clear();
        if (id != 0) { ids_.push_back(id); primary_ = id; }
    }

    // Adds the node and makes it the primary.
    void add(NodeId id)
    {
        if (id == 0) return;
        const auto at = std::lower_bound(ids_.begin(), ids_.end(), id);
        if (at == ids_.end() || *at != id) ids_.insert(at, id);
        primary_ = id;
    }

    // Takes the node out. A primary taken out passes to the lowest id left.
    void remove(NodeId id)
    {
        const auto at = std::lower_bound(ids_.begin(), ids_.end(), id);
        if (id == 0 || at == ids_.end() || *at != id) return;
        ids_.erase(at);
        if (pending_ == id) pending_ = 0;
        if (primary_ == id) primary_ = ids_.empty() ? 0 : ids_.front();
    }

    void toggle(NodeId id)
    {
        if (contains(id)) remove(id); else add(id);
    }

    // Replaces (or, with additive, extends) the selection with these ids. The
    // primary becomes the lowest new id, or stays when nothing new was added.
    void choose(std::vector<NodeId> ids, bool additive)
    {
        ids.erase(std::remove(ids.begin(), ids.end(), NodeId{0}), ids.end());
        std::sort(ids.begin(), ids.end());
        ids.erase(std::unique(ids.begin(), ids.end()), ids.end());
        if (!additive) clear();
        NodeId first_new = 0;
        for (const auto id : ids) {
            if (!contains(id) && first_new == 0) first_new = id;
            const auto at = std::lower_bound(ids_.begin(), ids_.end(), id);
            if (at == ids_.end() || *at != id) ids_.insert(at, id);
        }
        if (first_new != 0) primary_ = first_new;
        else if (primary_ == 0 && !ids_.empty()) primary_ = ids_.front();
    }

    void select_all(const GraphDocument& graph)
    {
        std::vector<NodeId> all;
        all.reserve(graph.nodes.size());
        for (const auto& n : graph.nodes) all.push_back(n.id);
        const NodeId keep = primary_;
        choose(std::move(all), false);
        if (contains(keep)) primary_ = keep;
    }

    // Drops ids the graph no longer has (after undo, redo or a delete).
    void prune(const GraphDocument& graph)
    {
        std::unordered_set<NodeId> present;
        for (const auto& n : graph.nodes) present.insert(n.id);
        std::vector<NodeId> gone;
        for (const auto id : ids_)
            if (present.count(id) == 0U) gone.push_back(id);
        for (const auto id : gone) remove(id);
    }

    // Mouse press. node 0 is empty canvas. Returns whether the press starts a
    // drag of the selection (only a press on a node that is now chosen does).
    bool press(NodeId node, bool additive)
    {
        pending_ = 0;
        if (node == 0) {
            if (!additive) clear();
            return false;
        }
        if (additive) {
            toggle(node);
            return contains(node);
        }
        if (contains(node)) {
            primary_ = node;
            if (ids_.size() > 1) pending_ = node;   // collapse on a click without moving
            return true;
        }
        set_only(node);
        return true;
    }

    // Mouse release after press(). A click (no move) on a chosen node of a
    // group leaves that node alone.
    void release(bool moved)
    {
        const NodeId p = pending_;
        pending_ = 0;
        if (p != 0 && !moved && contains(p)) set_only(p);
    }

private:
    std::vector<NodeId> ids_;
    NodeId primary_ = 0;
    NodeId pending_ = 0;
};

// Deletes these nodes and every wire that touches one. Returns how many nodes
// went; unknown ids are ignored.
inline std::size_t remove_nodes(GraphDocument& graph, const std::vector<NodeId>& ids)
{
    const std::unordered_set<NodeId> gone(ids.begin(), ids.end());
    auto& c = graph.connections;
    c.erase(std::remove_if(c.begin(), c.end(), [&](const GraphConnection& w) {
        return gone.count(w.from.node_id) != 0U || gone.count(w.to.node_id) != 0U;
    }), c.end());
    const auto before = graph.nodes.size();
    graph.nodes.erase(std::remove_if(graph.nodes.begin(), graph.nodes.end(), [&](const GraphNode& n) {
        return gone.count(n.id) != 0U;
    }), graph.nodes.end());
    return before - graph.nodes.size();
}

} // namespace mtb::blueprint
