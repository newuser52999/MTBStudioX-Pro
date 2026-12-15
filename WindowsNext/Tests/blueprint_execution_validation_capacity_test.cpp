#include "../Source/Core/blueprint_execution_validation.hpp"

#include <cstdlib>

int main()
{
    using namespace mtb::blueprint;
    GraphValidationOptions options;
    options.max_nodes = 2U;
    options.max_edges = 1U;
    options.max_issues = 1U;
    BlueprintExecutionValidator validator(options);

    BlueprintGraphDefinition graph;
    graph.graph_id = 1U;
    ScheduledNodeSpec first;
    first.node_id = 1U;
    first.node_type_id = "test.entry";
    first.entry_point = true;
    ScheduledNodeSpec second;
    second.node_id = 2U;
    second.node_type_id = "test.next";
    graph.nodes = {first, second};
    graph.edges = {GraphEdge{1U, 2U}};
    if (!validator.validate(graph).valid) return EXIT_FAILURE;

    // Node count overflow returns before visiting invalid appended nodes.
    graph.nodes.push_back(ScheduledNodeSpec{});
    const auto node_overflow = validator.validate(graph);
    if (node_overflow.valid || node_overflow.error_count != 1U ||
        node_overflow.issues.size() != 1U ||
        node_overflow.issues[0].code != ValidationCode::CapacityLimitExceeded ||
        !node_overflow.unreachable_nodes.empty()) return EXIT_FAILURE;

    graph.nodes.pop_back();
    graph.edges.push_back(GraphEdge{0U, 0U});
    const auto edge_overflow = validator.validate(graph);
    if (edge_overflow.valid || edge_overflow.error_count != 1U ||
        edge_overflow.issues.size() != 1U ||
        edge_overflow.issues[0].code != ValidationCode::CapacityLimitExceeded)
        return EXIT_FAILURE;

    // Both capacity errors are counted even when issue storage is capped.
    graph.nodes.push_back(ScheduledNodeSpec{});
    const auto both = validator.validate(graph);
    if (both.valid || both.error_count != 2U || both.issues.size() != 1U ||
        both.has_data_cycles || both.has_execution_cycles) return EXIT_FAILURE;
    return EXIT_SUCCESS;
}
