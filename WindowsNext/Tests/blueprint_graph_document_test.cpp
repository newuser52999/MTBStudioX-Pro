#include "../Source/Core/blueprint_graph_document.hpp"

#include <cassert>
#include <cstddef>

using namespace mtb::blueprint;

namespace {

GraphDocument valid_graph()
{
    GraphDocument graph;
    graph.id = 7U;
    graph.nodes = {
        {1U, 10U, {{11U, PinDirection::Output, PinType::Float, false}}},
        {2U, 20U, {{21U, PinDirection::Input, PinType::Float, true}}}
    };
    graph.connections = {{{1U, 11U}, {2U, 21U}}};
    return graph;
}

bool has_code(
    const GraphValidationResult& result,
    GraphDiagnosticCode code)
{
    for (const auto& diagnostic : result.diagnostics) {
        if (diagnostic.code == code) {
            return true;
        }
    }
    return false;
}

} // namespace

int main()
{
    const auto graph = valid_graph();
    assert(validate_graph(graph).valid());

    auto invalid = graph;
    invalid.schema_version = current_graph_schema_version + 1U;
    assert(has_code(validate_graph(invalid),
                    GraphDiagnosticCode::UnsupportedSchemaVersion));

    invalid = graph;
    invalid.nodes.push_back(invalid.nodes.front());
    assert(has_code(validate_graph(invalid),
                    GraphDiagnosticCode::DuplicateNodeId));

    invalid = graph;
    invalid.nodes[0].pins.push_back(invalid.nodes[0].pins.front());
    assert(has_code(validate_graph(invalid),
                    GraphDiagnosticCode::DuplicatePinId));

    invalid = graph;
    invalid.connections.front().to.pin_id = 999U;
    assert(has_code(validate_graph(invalid),
                    GraphDiagnosticCode::InvalidConnectionEndpoint));

    invalid = graph;
    invalid.nodes[1].pins.front().direction = PinDirection::Output;
    assert(has_code(validate_graph(invalid),
                    GraphDiagnosticCode::WrongConnectionDirection));

    invalid = graph;
    invalid.nodes[1].pins.front().type = PinType::String;
    assert(has_code(validate_graph(invalid),
                    GraphDiagnosticCode::IncompatiblePinTypes));

    invalid = graph;
    invalid.connections.push_back(invalid.connections.front());
    assert(has_code(validate_graph(invalid),
                    GraphDiagnosticCode::DuplicateConnection));

    invalid = graph;
    invalid.nodes[0].pins[0].type = static_cast<PinType>(255U);
    assert(has_code(validate_graph(invalid),
                    GraphDiagnosticCode::InvalidPinDefinition));

    invalid = graph;
    invalid.id = 0U;
    assert(has_code(validate_graph(invalid),
                    GraphDiagnosticCode::InvalidGraphId));

    GraphValidationLimits limits;
    limits.max_nodes = 1U;
    const auto limited = validate_graph(graph, limits);
    assert(!limited.valid());
    assert(has_code(limited, GraphDiagnosticCode::GraphLimitExceeded));

    // Validation must not mutate the source document.
    assert(graph.nodes.size() == 2U);
    assert(graph.connections.size() == 1U);

    return 0;
}
