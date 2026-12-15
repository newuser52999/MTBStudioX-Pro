#include "../Source/Core/blueprint_execution_validation.hpp"

using namespace mtb::blueprint;

int main()
{
    GraphValidationOptions options;
    options.max_nodes = 2U;
    options.max_edges = 1U;
    BlueprintExecutionValidator validator(options);
    BlueprintGraphDefinition graph;
    graph.graph_id = 1U;
    graph.nodes.resize(3U);
    const auto nodes = validator.validate(graph);
    if (nodes.valid || nodes.error_count != 1U) return 1;
    graph.nodes.clear();
    graph.edges.resize(2U);
    const auto edges = validator.validate(graph);
    if (edges.valid || edges.error_count != 1U) return 2;
    graph.nodes.resize(3U);
    const auto both = validator.validate(graph);
    if (both.valid || both.error_count != 2U) return 3;
    return 0;
}
