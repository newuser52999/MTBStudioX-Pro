#include "../Source/Core/blueprint_graph_serialization.hpp"

#include <cassert>
#include <sstream>
#include <string>

using namespace mtb::blueprint;

namespace {

GraphDocument sample_graph()
{
    GraphDocument graph;
    graph.id = 42U;
    graph.nodes = {
        {100U, 7U, {
            {1U, PinDirection::Output, PinType::Float, false},
            {2U, PinDirection::Output, PinType::Execution, false}
        }},
        {200U, 8U, {
            {3U, PinDirection::Input, PinType::Float, true},
            {4U, PinDirection::Input, PinType::Execution, false}
        }}
    };
    graph.connections = {
        {{100U, 1U}, {200U, 3U}},
        {{100U, 2U}, {200U, 4U}}
    };
    return graph;
}

} // namespace

int main()
{
    const auto original = sample_graph();

    std::stringstream stream;
    assert(save_graph_document(stream, original));

    GraphDocument restored;
    assert(load_graph_document(stream, restored));
    assert(restored.schema_version == original.schema_version);
    assert(restored.id == original.id);
    assert(restored.nodes.size() == original.nodes.size());
    assert(restored.connections.size() == original.connections.size());
    assert(restored.nodes[0].pins[1].type == PinType::Execution);
    assert(restored.nodes[1].pins[0].required);
    assert(restored.connections[1].to.pin_id == 4U);

    // Failed loads must leave the caller's existing document unchanged.
    const auto preserved_id = restored.id;
    std::stringstream bad_header("NOT_A_GRAPH 1 1 9 0 0");
    assert(load_graph_document(bad_header, restored).error ==
           GraphSerializationError::InvalidHeader);
    assert(restored.id == preserved_id);

    std::stringstream unsupported("MTBBP 99 1 9 0 0");
    assert(load_graph_document(unsupported, restored).error ==
           GraphSerializationError::UnsupportedFormatVersion);
    assert(restored.id == preserved_id);

    std::stringstream negative("MTBBP 1 1 -1 0 0");
    assert(load_graph_document(negative, restored).error ==
           GraphSerializationError::InvalidNumber);
    assert(restored.id == preserved_id);

    std::stringstream bad_enum(
        "MTBBP 1 1 9 1 0 10 20 1 1 99 2 0");
    assert(load_graph_document(bad_enum, restored).error ==
           GraphSerializationError::InvalidEnumValue);
    assert(restored.id == preserved_id);

    std::stringstream bad_bool(
        "MTBBP 1 1 9 1 0 10 20 1 1 1 2 8");
    assert(load_graph_document(bad_bool, restored).error ==
           GraphSerializationError::InvalidBoolean);
    assert(restored.id == preserved_id);

    std::stringstream too_many("MTBBP 1 1 9 999999999 0");
    GraphSerializationLimits limits;
    limits.validation.max_nodes = 10U;
    assert(load_graph_document(too_many, restored, limits).error ==
           GraphSerializationError::LimitExceeded);
    assert(restored.id == preserved_id);

    std::stringstream trailing;
    assert(save_graph_document(trailing, original));
    trailing << "unexpected";
    assert(load_graph_document(trailing, restored).error ==
           GraphSerializationError::TrailingData);
    assert(restored.id == preserved_id);

    auto invalid = original;
    invalid.nodes[0].pins[0].id = 0U;
    std::stringstream rejected;
    assert(save_graph_document(rejected, invalid).error ==
           GraphSerializationError::InvalidDocument);

    return 0;
}
