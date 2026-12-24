#pragma once
// MTBStudioX Pro — bounded source/module dependency graph.
// C++17, header-only. Accepts normalized index records from a trusted source
// scanner; it does not parse C++ or claim that unindexed dependencies are absent.
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace mtb::ai::architecture {

enum class NodeKind : std::uint8_t { SourceFile, HeaderFile, Module, Library, Test, AssetPipeline };
enum class EdgeKind : std::uint8_t { Includes, Calls, Links, Tests, Generates, Consumes };
enum class GraphStatus : std::uint8_t { CompleteForInput, InvalidInput, CapacityReached, CycleDetected };

struct DependencyNode {
    std::string id;             // Stable normalized ID, e.g. file:WindowsNext/Source/Core/foo.hpp
    NodeKind kind = NodeKind::SourceFile;
    std::string path_or_name;
    std::string source_revision;
    std::string owner;
};

struct DependencyEdge {
    std::string from;
    std::string to;
    EdgeKind kind = EdgeKind::Includes;
};

struct GraphBuildReport {
    GraphStatus status = GraphStatus::InvalidInput;
    std::size_t accepted_nodes = 0;
    std::size_t accepted_edges = 0;
    std::size_t rejected_edges = 0;
    std::vector<std::string> warnings;
};

class DependencyGraph {
    static constexpr std::size_t kMaxNodes = 32768;
    static constexpr std::size_t kMaxEdges = 131072;
    std::string revision_;
    std::vector<DependencyNode> nodes_;
    std::vector<DependencyEdge> edges_;

    static bool valid_node(const DependencyNode& n) {
        return !n.id.empty() && n.id.size() <= 512 &&
            !n.path_or_name.empty() && n.path_or_name.size() <= 512 &&
            n.source_revision.size() <= 128 && !n.owner.empty() && n.owner.size() <= 128 &&
            static_cast<unsigned>(n.kind) <= static_cast<unsigned>(NodeKind::AssetPipeline);
    }
    std::size_t node_index(const std::string& id) const {
        for (std::size_t i = 0; i < nodes_.size(); ++i)
            if (nodes_[i].id == id) return i;
        return nodes_.size();
    }

public:
    explicit DependencyGraph(std::string source_revision = {})
        : revision_(std::move(source_revision)) {}

    const std::string& source_revision() const noexcept { return revision_; }
    const std::vector<DependencyNode>& nodes() const noexcept { return nodes_; }
    const std::vector<DependencyEdge>& edges() const noexcept { return edges_; }

    bool add_node(const DependencyNode& node) {
        if (revision_.empty() || revision_.size() > 128 || !valid_node(node) ||
            node.source_revision != revision_ || nodes_.size() >= kMaxNodes ||
            node_index(node.id) != nodes_.size()) return false;
        nodes_.push_back(node);
        return true;
    }

    bool add_edge(const DependencyEdge& edge) {
        if (static_cast<unsigned>(edge.kind) > static_cast<unsigned>(EdgeKind::Consumes) ||
            edge.from == edge.to || edges_.size() >= kMaxEdges) return false;
        const auto from = node_index(edge.from), to = node_index(edge.to);
        if (from == nodes_.size() || to == nodes_.size()) return false;
        const auto duplicate = std::find_if(edges_.begin(), edges_.end(),
            [&](const DependencyEdge& e) {
                return e.from == edge.from && e.to == edge.to && e.kind == edge.kind;
            });
        if (duplicate != edges_.end()) return false;
        edges_.push_back(edge);
        return true;
    }

    // Impact analysis follows reverse dependency edges: which nodes rely on
    // the changed node, transitively. Results are stable and exclude the root.
    std::vector<std::string> affected_by(const std::string& changed_id) const {
        std::vector<std::string> result;
        if (node_index(changed_id) == nodes_.size()) return result;
        std::vector<std::string> frontier{changed_id};
        while (!frontier.empty()) {
            const auto current = frontier.back();
            frontier.pop_back();
            for (const auto& edge : edges_) {
                if (edge.to != current) continue;
                if (std::find(result.begin(), result.end(), edge.from) == result.end()) {
                    result.push_back(edge.from);
                    frontier.push_back(edge.from);
                }
            }
        }
        std::sort(result.begin(), result.end());
        return result;
    }

    // Topological ordering is available only for acyclic directed graphs.
    // Edge direction means "from depends on to"; dependencies appear first.
    bool topological_order(std::vector<std::string>& order) const {
        order.clear();
        std::vector<std::size_t> indegree(nodes_.size(), 0);
        std::vector<std::vector<std::size_t>> outgoing(nodes_.size());
        for (const auto& edge : edges_) {
            const auto from = node_index(edge.from), to = node_index(edge.to);
            if (from == nodes_.size() || to == nodes_.size()) return false;
            outgoing[to].push_back(from);
            ++indegree[from];
        }
        std::vector<std::size_t> ready;
        for (std::size_t i = 0; i < indegree.size(); ++i)
            if (indegree[i] == 0) ready.push_back(i);
        while (!ready.empty()) {
            const auto current = ready.back();
            ready.pop_back();
            order.push_back(nodes_[current].id);
            for (const auto next : outgoing[current])
                if (--indegree[next] == 0) ready.push_back(next);
        }
        if (order.size() != nodes_.size()) {
            order.clear();
            return false;
        }
        return true;
    }

    GraphBuildReport validate() const {
        GraphBuildReport report;
        report.accepted_nodes = nodes_.size();
        report.accepted_edges = edges_.size();
        std::vector<std::string> order;
        if (!topological_order(order)) {
            report.status = GraphStatus::CycleDetected;
            report.warnings.push_back("Dependency cycle detected; topological order unavailable.");
        } else {
            report.status = GraphStatus::CompleteForInput;
            report.warnings.push_back("Graph is complete only for the records supplied by the source indexer.");
        }
        return report;
    }
};

} // namespace mtb::ai::architecture
