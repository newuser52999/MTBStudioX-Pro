#pragma once
// Shared Core Blueprint graph validation, connection checks and cycle detection.
// C++20, header-only, local-first.

#include "blueprint_graph_scheduler.hpp"
#include "blueprint_node_registry.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <limits>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace mtb::blueprint {

enum class ValidationSeverity : std::uint8_t {
    Info,
    Warning,
    Error
};

[[nodiscard]] constexpr std::string_view validation_severity_name(
    const ValidationSeverity severity) noexcept
{
    switch (severity) {
    case ValidationSeverity::Info:
        return "Info";
    case ValidationSeverity::Warning:
        return "Warning";
    case ValidationSeverity::Error:
        return "Error";
    }
    return "Unknown";
}

enum class ValidationCode : std::uint8_t {
    InvalidGraphId,
    EmptyGraph,
    CapacityLimitExceeded,
    InvalidNodeId,
    DuplicateNodeId,
    EmptyNodeType,
    UnregisteredNodeType,
    DisabledNodeType,
    StudioDomainMismatch,
    InvalidEdgeEndpoint,
    SelfLoopEdge,
    DuplicateEdge,
    DataDependencyCycle,
    ExecutionCycleDetected,
    MissingEntryPoint,
    UnreachableNode,
    DisabledDataDependency,
    MissingRequiredInput,
    PinTypeMismatch
};

[[nodiscard]] constexpr std::string_view validation_code_name(
    const ValidationCode code) noexcept
{
    switch (code) {
    case ValidationCode::InvalidGraphId:
        return "InvalidGraphId";
    case ValidationCode::EmptyGraph:
        return "EmptyGraph";
    case ValidationCode::CapacityLimitExceeded:
        return "CapacityLimitExceeded";
    case ValidationCode::InvalidNodeId:
        return "InvalidNodeId";
    case ValidationCode::DuplicateNodeId:
        return "DuplicateNodeId";
    case ValidationCode::EmptyNodeType:
        return "EmptyNodeType";
    case ValidationCode::UnregisteredNodeType:
        return "UnregisteredNodeType";
    case ValidationCode::DisabledNodeType:
        return "DisabledNodeType";
    case ValidationCode::StudioDomainMismatch:
        return "StudioDomainMismatch";
    case ValidationCode::InvalidEdgeEndpoint:
        return "InvalidEdgeEndpoint";
    case ValidationCode::SelfLoopEdge:
        return "SelfLoopEdge";
    case ValidationCode::DuplicateEdge:
        return "DuplicateEdge";
    case ValidationCode::DataDependencyCycle:
        return "DataDependencyCycle";
    case ValidationCode::ExecutionCycleDetected:
        return "ExecutionCycleDetected";
    case ValidationCode::MissingEntryPoint:
        return "MissingEntryPoint";
    case ValidationCode::UnreachableNode:
        return "UnreachableNode";
    case ValidationCode::DisabledDataDependency:
        return "DisabledDataDependency";
    case ValidationCode::MissingRequiredInput:
        return "MissingRequiredInput";
    case ValidationCode::PinTypeMismatch:
        return "PinTypeMismatch";
    }
    return "Unknown";
}

struct ValidationIssue {
    ValidationSeverity severity = ValidationSeverity::Error;
    ValidationCode code = ValidationCode::InvalidGraphId;
    GraphId graph_id = 0;
    NodeId node_id = 0;
    NodeId related_node_id = 0;
    std::string message{};
};

struct GraphValidationOptions {
    std::size_t max_nodes = 4'096U;
    std::size_t max_edges = 16'384U;
    std::size_t max_issues = 512U;
    bool require_registered_node_types = true;
    bool require_entry_point = true;
    bool allow_execution_cycles = true;
    bool report_unreachable_nodes = true;
    bool validate_static_inputs = true;
    bool enforce_studio_domain_compatibility = false;
};

struct CycleDetectionResult {
    bool has_cycle = false;
    std::vector<NodeId> cycle_nodes{};
    std::vector<std::vector<NodeId>> cyclic_components{};
};

struct GraphValidationReport {
    GraphId graph_id = 0;
    bool valid = true;
    std::size_t error_count = 0;
    std::size_t warning_count = 0;
    std::size_t info_count = 0;
    bool has_data_cycles = false;
    bool has_execution_cycles = false;
    std::vector<NodeId> unreachable_nodes{};
    std::vector<NodeId> data_cycle_nodes{};
    std::vector<NodeId> execution_cycle_nodes{};
    std::vector<ValidationIssue> issues{};

    [[nodiscard]] explicit operator bool() const noexcept
    {
        return valid;
    }
};

class BlueprintExecutionValidator final {
public:
    explicit BlueprintExecutionValidator(
        const GraphValidationOptions& options = {}) noexcept
        : options_(sanitize_options(options))
    {
    }

    [[nodiscard]] static bool validate_pin_compatibility(
        const NodePinDescriptor& pin,
        const RuntimeValue& value) noexcept
    {
        if (pin.value_kind == RuntimeValueKind::Null) {
            return true;
        }
        if (value.is_null()) {
            return !pin.required;
        }
        return value.kind() == pin.value_kind;
    }

    [[nodiscard]] static bool is_domain_compatible(
        const StudioDomain graph_domain,
        const StudioDomain node_domain) noexcept
    {
        if (graph_domain == StudioDomain::Hybrid ||
            node_domain == StudioDomain::Core ||
            node_domain == StudioDomain::Hybrid)
        {
            return true;
        }
        return graph_domain == node_domain;
    }

    [[nodiscard]] static CycleDetectionResult detect_cycles(
        const BlueprintGraphDefinition& graph,
        const DependencyFilter filter = DependencyFilter::AllEnabled)
    {
        CycleDetectionResult result;

        std::unordered_map<NodeId, std::vector<NodeId>> adj;
        std::unordered_set<NodeId> self_loops;
        std::vector<NodeId> node_ids;
        node_ids.reserve(graph.nodes.size());

        for (const auto& node : graph.nodes) {
            if (node.node_id != 0U && adj.find(node.node_id) == adj.end()) {
                adj.emplace(node.node_id, std::vector<NodeId>{});
                node_ids.push_back(node.node_id);
            }
        }
        std::ranges::sort(node_ids);

        for (const auto& edge : graph.edges) {
            if (!edge.enabled) {
                continue;
            }
            if (filter == DependencyFilter::DataDependenciesOnly &&
                edge.kind != GraphEdgeKind::DataDependency)
            {
                continue;
            }
            if (filter == DependencyFilter::ExecutionOnly &&
                edge.kind != GraphEdgeKind::Execution)
            {
                continue;
            }
            if (adj.find(edge.from_node) == adj.end() ||
                adj.find(edge.to_node) == adj.end())
            {
                continue;
            }
            if (edge.from_node == edge.to_node) {
                self_loops.insert(edge.from_node);
            }
            adj[edge.from_node].push_back(edge.to_node);
        }

        struct TarjanState {
            std::unordered_map<NodeId, std::size_t> index;
            std::unordered_map<NodeId, std::size_t> lowlink;
            std::unordered_set<NodeId> on_stack;
            std::vector<NodeId> stack;
            std::size_t next_index = 0U;
            const std::unordered_map<NodeId, std::vector<NodeId>>* adj_ptr = nullptr;
            const std::unordered_set<NodeId>* self_ptr = nullptr;
            CycleDetectionResult* out = nullptr;

            void strongconnect(const NodeId v)
            {
                index[v] = next_index;
                lowlink[v] = next_index;
                ++next_index;
                stack.push_back(v);
                on_stack.insert(v);

                const auto& neighbors = adj_ptr->at(v);
                for (const NodeId w : neighbors) {
                    if (index.find(w) == index.end()) {
                        strongconnect(w);
                        lowlink[v] = (std::min)(lowlink[v], lowlink[w]);
                    } else if (on_stack.find(w) != on_stack.end()) {
                        lowlink[v] = (std::min)(lowlink[v], index[w]);
                    }
                }

                if (lowlink[v] == index[v]) {
                    std::vector<NodeId> scc;
                    for (;;) {
                        const NodeId w = stack.back();
                        stack.pop_back();
                        on_stack.erase(w);
                        scc.push_back(w);
                        if (w == v) {
                            break;
                        }
                    }
                    const bool is_cycle = scc.size() > 1U ||
                        (scc.size() == 1U &&
                         self_ptr->find(scc[0]) != self_ptr->end());
                    if (is_cycle) {
                        std::ranges::sort(scc);
                        out->has_cycle = true;
                        for (const NodeId n : scc) {
                            out->cycle_nodes.push_back(n);
                        }
                        out->cyclic_components.push_back(std::move(scc));
                    }
                }
            }
        };

        TarjanState state;
        state.adj_ptr = &adj;
        state.self_ptr = &self_loops;
        state.out = &result;

        for (const NodeId nid : node_ids) {
            if (state.index.find(nid) == state.index.end()) {
                state.strongconnect(nid);
            }
        }

        std::ranges::sort(result.cycle_nodes);
        result.cycle_nodes.erase(
            std::unique(result.cycle_nodes.begin(), result.cycle_nodes.end()),
            result.cycle_nodes.end());
        return result;
    }

    [[nodiscard]] static std::vector<NodeId> find_unreachable_nodes(
        const BlueprintGraphDefinition& graph)
    {
        std::unordered_map<NodeId, bool> enabled_nodes;
        std::vector<NodeId> entry_nodes;
        std::unordered_map<NodeId, std::vector<NodeId>> forward_exec;
        std::unordered_map<NodeId, std::vector<NodeId>> data_providers;

        for (const auto& node : graph.nodes) {
            if (node.node_id == 0U) {
                continue;
            }
            enabled_nodes[node.node_id] = node.enabled;
            if (node.enabled && node.entry_point) {
                entry_nodes.push_back(node.node_id);
            }
        }

        for (const auto& edge : graph.edges) {
            if (!edge.enabled) {
                continue;
            }
            const auto fit = enabled_nodes.find(edge.from_node);
            const auto tit = enabled_nodes.find(edge.to_node);
            if (fit == enabled_nodes.end() || tit == enabled_nodes.end() ||
                !fit->second || !tit->second)
            {
                continue;
            }
            if (edge.kind == GraphEdgeKind::DataDependency) {
                data_providers[edge.to_node].push_back(edge.from_node);
                forward_exec[edge.from_node].push_back(edge.to_node);
            } else {
                forward_exec[edge.from_node].push_back(edge.to_node);
            }
        }

        std::unordered_set<NodeId> visited;
        std::deque<NodeId> bfs;
        for (const NodeId entry : entry_nodes) {
            if (visited.insert(entry).second) {
                bfs.push_back(entry);
            }
        }

        while (!bfs.empty()) {
            const NodeId cur = bfs.front();
            bfs.pop_front();

            if (const auto it = forward_exec.find(cur); it != forward_exec.end()) {
                for (const NodeId next : it->second) {
                    if (visited.insert(next).second) {
                        bfs.push_back(next);
                    }
                }
            }
            if (const auto pit = data_providers.find(cur);
                pit != data_providers.end())
            {
                for (const NodeId prov : pit->second) {
                    if (visited.insert(prov).second) {
                        bfs.push_back(prov);
                    }
                }
            }
        }

        std::vector<NodeId> unreachable;
        for (const auto& [nid, is_enabled] : enabled_nodes) {
            if (is_enabled && visited.find(nid) == visited.end()) {
                unreachable.push_back(nid);
            }
        }
        std::ranges::sort(unreachable);
        return unreachable;
    }

    [[nodiscard]] GraphValidationReport validate(
        const BlueprintGraphDefinition& graph,
        const BlueprintNodeRegistry* registry = nullptr) const
    {
        GraphValidationReport report;
        report.graph_id = graph.graph_id;

        if (graph.graph_id == 0U) {
            add_issue(
                report,
                ValidationSeverity::Error,
                ValidationCode::InvalidGraphId,
                0U,
                0U,
                "Graph ID must be non-zero");
        }

        if (graph.nodes.size() > options_.max_nodes) {
            add_issue(
                report,
                ValidationSeverity::Error,
                ValidationCode::CapacityLimitExceeded,
                0U,
                0U,
                "Graph node count exceeds configured validation limit");
        }
        if (graph.edges.size() > options_.max_edges) {
            add_issue(
                report,
                ValidationSeverity::Error,
                ValidationCode::CapacityLimitExceeded,
                0U,
                0U,
                "Graph edge count exceeds configured validation limit");
        }

        if (graph.nodes.size() > options_.max_nodes ||
            graph.edges.size() > options_.max_edges) {
            finalize_report(report);
            return report;
        }

        if (graph.nodes.empty()) {
            add_issue(
                report,
                ValidationSeverity::Warning,
                ValidationCode::EmptyGraph,
                0U,
                0U,
                "Graph contains no nodes");
            finalize_report(report);
            return report;
        }

        std::unordered_map<NodeId, const ScheduledNodeSpec*> node_map;
        node_map.reserve(graph.nodes.size());
        std::size_t enabled_entry_points = 0U;
        std::size_t enabled_node_count = 0U;

        for (const auto& node : graph.nodes) {
            if (node.node_id == 0U) {
                add_issue(
                    report,
                    ValidationSeverity::Error,
                    ValidationCode::InvalidNodeId,
                    0U,
                    0U,
                    "Node ID must be non-zero");
                continue;
            }
            if (!node_map.emplace(node.node_id, &node).second) {
                add_issue(
                    report,
                    ValidationSeverity::Error,
                    ValidationCode::DuplicateNodeId,
                    node.node_id,
                    0U,
                    "Duplicate NodeId within graph");
                continue;
            }

            if (node.enabled) {
                ++enabled_node_count;
                if (node.entry_point) {
                    ++enabled_entry_points;
                }
            }

            if (node.node_type_id.empty()) {
                add_issue(
                    report,
                    ValidationSeverity::Error,
                    ValidationCode::EmptyNodeType,
                    node.node_id,
                    0U,
                    "Node type_id must not be empty");
                continue;
            }

            if (options_.enforce_studio_domain_compatibility &&
                !is_domain_compatible(graph.domain, node.domain))
            {
                add_issue(
                    report,
                    ValidationSeverity::Error,
                    ValidationCode::StudioDomainMismatch,
                    node.node_id,
                    0U,
                    "Node studio domain is incompatible with graph domain");
            }

            if (registry != nullptr && options_.require_registered_node_types) {
                const auto desc = registry->find(node.node_type_id);
                if (!desc.has_value()) {
                    add_issue(
                        report,
                        ValidationSeverity::Error,
                        ValidationCode::UnregisteredNodeType,
                        node.node_id,
                        0U,
                        "Node type is not registered in BlueprintNodeRegistry");
                } else {
                    if (!desc->enabled && node.enabled) {
                        add_issue(
                            report,
                            ValidationSeverity::Warning,
                            ValidationCode::DisabledNodeType,
                            node.node_id,
                            0U,
                            "Enabled graph node references disabled node type");
                    }
                    if (options_.enforce_studio_domain_compatibility &&
                        !is_domain_compatible(graph.domain, desc->domain))
                    {
                        add_issue(
                            report,
                            ValidationSeverity::Error,
                            ValidationCode::StudioDomainMismatch,
                            node.node_id,
                            0U,
                            "Registered node descriptor domain mismatch");
                    }
                    if (options_.validate_static_inputs &&
                        !node.static_inputs.empty())
                    {
                        validate_node_static_inputs(
                            report, node, *desc);
                    }
                }
            }
        }

        if (options_.require_entry_point &&
            enabled_node_count > 0U &&
            enabled_entry_points == 0U)
        {
            add_issue(
                report,
                ValidationSeverity::Error,
                ValidationCode::MissingEntryPoint,
                0U,
                0U,
                "Graph has enabled nodes but no enabled entry_point");
        }

        struct EdgeKey {
            NodeId from = 0;
            NodeId to = 0;
            GraphEdgeKind kind = GraphEdgeKind::Execution;

            bool operator==(const EdgeKey&) const noexcept = default;
        };
        struct EdgeKeyHash {
            [[nodiscard]] std::size_t operator()(
                const EdgeKey& k) const noexcept
            {
                std::uint64_t h = k.from * 0x9E3779B97F4A7C15ULL;
                h ^= (k.to * 0xBF58476D1CE4E5B9ULL) +
                    static_cast<std::uint64_t>(k.kind);
                return static_cast<std::size_t>(h ^ (h >> 29U));
            }
        };

        std::unordered_set<EdgeKey, EdgeKeyHash> seen_edges;
        seen_edges.reserve(graph.edges.size());

        for (const auto& edge : graph.edges) {
            if (edge.from_node == 0U || edge.to_node == 0U) {
                add_issue(
                    report,
                    ValidationSeverity::Error,
                    ValidationCode::InvalidEdgeEndpoint,
                    edge.from_node,
                    edge.to_node,
                    "Edge endpoint NodeId must be non-zero");
                continue;
            }
            const auto from_it = node_map.find(edge.from_node);
            const auto to_it = node_map.find(edge.to_node);
            if (from_it == node_map.end() || to_it == node_map.end()) {
                add_issue(
                    report,
                    ValidationSeverity::Error,
                    ValidationCode::InvalidEdgeEndpoint,
                    edge.from_node,
                    edge.to_node,
                    "Edge references unknown NodeId not present in graph");
                continue;
            }
            if (!seen_edges.emplace(
                    EdgeKey{edge.from_node, edge.to_node, edge.kind}).second)
            {
                add_issue(
                    report,
                    ValidationSeverity::Warning,
                    ValidationCode::DuplicateEdge,
                    edge.from_node,
                    edge.to_node,
                    "Duplicate edge between identical endpoints and kind");
            }
            if (edge.from_node == edge.to_node && edge.enabled) {
                const ValidationSeverity sev =
                    edge.kind == GraphEdgeKind::DataDependency
                    ? ValidationSeverity::Error
                    : ValidationSeverity::Warning;
                add_issue(
                    report,
                    sev,
                    ValidationCode::SelfLoopEdge,
                    edge.from_node,
                    edge.to_node,
                    "Node has an enabled self-loop edge");
            }
            if (edge.enabled &&
                edge.kind == GraphEdgeKind::DataDependency &&
                !from_it->second->enabled &&
                to_it->second->enabled)
            {
                add_issue(
                    report,
                    ValidationSeverity::Warning,
                    ValidationCode::DisabledDataDependency,
                    edge.to_node,
                    edge.from_node,
                    "Enabled node has DataDependency on a disabled node");
            }
        }

        const CycleDetectionResult data_cycles =
            detect_cycles(graph, DependencyFilter::DataDependenciesOnly);
        if (data_cycles.has_cycle) {
            report.has_data_cycles = true;
            report.data_cycle_nodes = data_cycles.cycle_nodes;
            for (const NodeId nid : data_cycles.cycle_nodes) {
                add_issue(
                    report,
                    ValidationSeverity::Error,
                    ValidationCode::DataDependencyCycle,
                    nid,
                    0U,
                    "Node participates in a DataDependency cycle");
            }
        }

        const CycleDetectionResult exec_cycles =
            detect_cycles(graph, DependencyFilter::ExecutionOnly);
        if (exec_cycles.has_cycle) {
            report.has_execution_cycles = true;
            report.execution_cycle_nodes = exec_cycles.cycle_nodes;
            const ValidationSeverity sev = options_.allow_execution_cycles
                ? ValidationSeverity::Warning
                : ValidationSeverity::Error;
            for (const NodeId nid : exec_cycles.cycle_nodes) {
                add_issue(
                    report,
                    sev,
                    ValidationCode::ExecutionCycleDetected,
                    nid,
                    0U,
                    options_.allow_execution_cycles
                        ? "Execution cycle detected (ensure runtime loop guard)"
                        : "Execution cycles are disallowed by validation options");
            }
        }

        if (options_.report_unreachable_nodes && enabled_entry_points > 0U) {
            report.unreachable_nodes = find_unreachable_nodes(graph);
            for (const NodeId nid : report.unreachable_nodes) {
                add_issue(
                    report,
                    ValidationSeverity::Warning,
                    ValidationCode::UnreachableNode,
                    nid,
                    0U,
                    "Enabled node is unreachable from any entry_point");
            }
        }

        finalize_report(report);
        return report;
    }

    [[nodiscard]] std::vector<GraphValidationReport> validate_batch(
        const std::span<const BlueprintGraphDefinition> graphs,
        const BlueprintNodeRegistry* registry = nullptr) const
    {
        std::vector<GraphValidationReport> reports;
        reports.reserve(graphs.size());
        for (const auto& g : graphs) {
            reports.push_back(validate(g, registry));
        }
        return reports;
    }

    [[nodiscard]] GraphValidationOptions options() const noexcept
    {
        return options_;
    }

private:
    [[nodiscard]] static GraphValidationOptions sanitize_options(
        GraphValidationOptions opts) noexcept
    {
        if (opts.max_nodes == 0U) {
            opts.max_nodes = 1U;
        }
        if (opts.max_edges == 0U) {
            opts.max_edges = 1U;
        }
        if (opts.max_issues == 0U) {
            opts.max_issues = 1U;
        }
        return opts;
    }

    void add_issue(
        GraphValidationReport& report,
        const ValidationSeverity severity,
        const ValidationCode code,
        const NodeId node_id,
        const NodeId related_node_id,
        std::string message) const
    {
        switch (severity) {
        case ValidationSeverity::Info:
            ++report.info_count;
            break;
        case ValidationSeverity::Warning:
            ++report.warning_count;
            break;
        case ValidationSeverity::Error:
            ++report.error_count;
            break;
        }
        if (report.issues.size() < options_.max_issues) {
            report.issues.push_back(ValidationIssue{
                severity,
                code,
                report.graph_id,
                node_id,
                related_node_id,
                std::move(message)
            });
        }
    }

    void validate_node_static_inputs(
        GraphValidationReport& report,
        const ScheduledNodeSpec& node,
        const NodeDescriptor& desc) const
    {
        for (std::size_t i = 0; i < desc.inputs.size(); ++i) {
            const auto& pin = desc.inputs[i];
            if (i >= node.static_inputs.size()) {
                if (pin.required) {
                    add_issue(
                        report,
                        ValidationSeverity::Error,
                        ValidationCode::MissingRequiredInput,
                        node.node_id,
                        0U,
                        "Static inputs omit required pin");
                }
                continue;
            }
            if (!validate_pin_compatibility(pin, node.static_inputs[i])) {
                add_issue(
                    report,
                    ValidationSeverity::Error,
                    ValidationCode::PinTypeMismatch,
                    node.node_id,
                    0U,
                    "Static input RuntimeValueKind does not match pin descriptor");
            }
        }
    }

    static void finalize_report(GraphValidationReport& report) noexcept
    {
        report.valid = (report.error_count == 0U);
    }

    GraphValidationOptions options_{};
};

} // namespace mtb::blueprint