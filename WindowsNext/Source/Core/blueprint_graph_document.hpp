#pragma once

// Versioned, runtime-independent Blueprint graph data contract.
// This file deliberately contains no GUI, persistence format, or executor policy.

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <unordered_set>
#include <vector>

namespace mtb::blueprint {

using GraphId = std::uint64_t;
using NodeId = std::uint64_t;
using PinId = std::uint64_t;

inline constexpr std::uint32_t current_graph_schema_version = 1U;

enum class PinDirection : std::uint8_t {
    Input,
    Output
};

enum class PinType : std::uint8_t {
    Execution,
    Boolean,
    Integer,
    Float,
    String,
    Vector3,
    Asset,
    Any
};

struct GraphPin {
    PinId id = 0U;
    PinDirection direction = PinDirection::Input;
    PinType type = PinType::Any;
    bool required = false;
};

struct GraphNode {
    NodeId id = 0U;
    std::uint32_t type_id = 0U;
    std::vector<GraphPin> pins;
};

struct GraphEndpoint {
    NodeId node_id = 0U;
    PinId pin_id = 0U;
};

struct GraphConnection {
    GraphEndpoint from;
    GraphEndpoint to;
};

struct GraphDocument {
    std::uint32_t schema_version = current_graph_schema_version;
    GraphId id = 0U;
    std::vector<GraphNode> nodes;
    std::vector<GraphConnection> connections;
};

enum class GraphDiagnosticCode : std::uint8_t {
    UnsupportedSchemaVersion,
    InvalidGraphId,
    InvalidNodeId,
    DuplicateNodeId,
    InvalidNodeType,
    InvalidPinId,
    DuplicatePinId,
    InvalidPinDefinition,
    GraphLimitExceeded,
    InvalidConnectionEndpoint,
    WrongConnectionDirection,
    IncompatiblePinTypes,
    DuplicateConnection
};

struct GraphDiagnostic {
    GraphDiagnosticCode code = GraphDiagnosticCode::InvalidGraphId;
    NodeId node_id = 0U;
    PinId pin_id = 0U;
    std::size_t connection_index = 0U;
};

struct GraphValidationLimits {
    std::size_t max_nodes = 100000U;
    std::size_t max_connections = 500000U;
    std::size_t max_pins_per_node = 4096U;
};

struct GraphValidationResult {
    std::vector<GraphDiagnostic> diagnostics;

    [[nodiscard]] bool valid() const noexcept
    {
        return diagnostics.empty();
    }
};

namespace detail {

inline bool compatible(PinType output, PinType input) noexcept
{
    return output == PinType::Any ||
           input == PinType::Any ||
           output == input;
}

inline const GraphNode* find_node(
    const GraphDocument& graph, NodeId id) noexcept
{
    const auto it = std::find_if(
        graph.nodes.begin(), graph.nodes.end(),
        [id](const GraphNode& node) { return node.id == id; });
    return it == graph.nodes.end() ? nullptr : &*it;
}

inline const GraphPin* find_pin(
    const GraphNode& node, PinId id) noexcept
{
    const auto it = std::find_if(
        node.pins.begin(), node.pins.end(),
        [id](const GraphPin& pin) { return pin.id == id; });
    return it == node.pins.end() ? nullptr : &*it;
}

} // namespace detail

// Validation is deterministic: diagnostics follow document order, then
// connection order. It never mutates the supplied graph.
[[nodiscard]] inline GraphValidationResult validate_graph(
    const GraphDocument& graph,
    const GraphValidationLimits& limits = {})
{
    GraphValidationResult result;

    const auto add = [&result](
        GraphDiagnosticCode code,
        NodeId node = 0U,
        PinId pin = 0U,
        std::size_t connection = 0U) {
        result.diagnostics.push_back({code, node, pin, connection});
    };

    if (graph.schema_version != current_graph_schema_version) {
        add(GraphDiagnosticCode::UnsupportedSchemaVersion);
    }
    if (graph.id == 0U) {
        add(GraphDiagnosticCode::InvalidGraphId);
    }
    if (graph.nodes.size() > limits.max_nodes ||
        graph.connections.size() > limits.max_connections) {
        add(GraphDiagnosticCode::GraphLimitExceeded);
        return result;
    }

    std::unordered_set<NodeId> node_ids;
    node_ids.reserve(graph.nodes.size());

    for (const auto& node : graph.nodes) {
        if (node.id == 0U) {
            add(GraphDiagnosticCode::InvalidNodeId, node.id);
        }
        else if (!node_ids.insert(node.id).second) {
            add(GraphDiagnosticCode::DuplicateNodeId, node.id);
        }

        if (node.type_id == 0U) {
            add(GraphDiagnosticCode::InvalidNodeType, node.id);
        }
        if (node.pins.size() > limits.max_pins_per_node) {
            add(GraphDiagnosticCode::InvalidPinId, node.id);
            continue;
        }

        std::unordered_set<PinId> pin_ids;
        pin_ids.reserve(node.pins.size());
        for (const auto& pin : node.pins) {
            if (pin.id == 0U) {
                add(GraphDiagnosticCode::InvalidPinId, node.id, pin.id);
            }
            else if (!pin_ids.insert(pin.id).second) {
                add(GraphDiagnosticCode::DuplicatePinId, node.id, pin.id);
            }

            const bool valid_direction =
                pin.direction == PinDirection::Input ||
                pin.direction == PinDirection::Output;
            const bool valid_type =
                pin.type >= PinType::Execution &&
                pin.type <= PinType::Any;
            if (!valid_direction || !valid_type) {
                add(GraphDiagnosticCode::InvalidPinDefinition,
                    node.id, pin.id);
            }
        }
    }

    std::unordered_set<std::uint64_t> connection_keys;
    connection_keys.reserve(graph.connections.size());

    for (std::size_t index = 0U;
         index < graph.connections.size(); ++index) {
        const auto& connection = graph.connections[index];
        const auto* from_node =
            detail::find_node(graph, connection.from.node_id);
        const auto* to_node =
            detail::find_node(graph, connection.to.node_id);

        if (from_node == nullptr || to_node == nullptr) {
            add(GraphDiagnosticCode::InvalidConnectionEndpoint,
                from_node == nullptr ? connection.from.node_id
                                     : connection.to.node_id,
                0U, index);
            continue;
        }

        const auto* from_pin =
            detail::find_pin(*from_node, connection.from.pin_id);
        const auto* to_pin =
            detail::find_pin(*to_node, connection.to.pin_id);
        if (from_pin == nullptr || to_pin == nullptr) {
            add(GraphDiagnosticCode::InvalidConnectionEndpoint,
                from_pin == nullptr ? connection.from.node_id
                                    : connection.to.node_id,
                from_pin == nullptr ? connection.from.pin_id
                                    : connection.to.pin_id,
                index);
            continue;
        }

        if (from_pin->direction != PinDirection::Output ||
            to_pin->direction != PinDirection::Input) {
            add(GraphDiagnosticCode::WrongConnectionDirection,
                connection.from.node_id, connection.from.pin_id, index);
            continue;
        }

        if (!detail::compatible(from_pin->type, to_pin->type)) {
            add(GraphDiagnosticCode::IncompatiblePinTypes,
                connection.to.node_id, connection.to.pin_id, index);
        }

        // A tuple hash is used only as a duplicate candidate key. Confirm
        // equality against prior connections to avoid hash collisions.
        const auto mix = [](std::uint64_t value) noexcept {
            value ^= value >> 30U;
            value *= UINT64_C(0xbf58476d1ce4e5b9);
            value ^= value >> 27U;
            value *= UINT64_C(0x94d049bb133111eb);
            return value ^ (value >> 31U);
        };
        const std::uint64_t key =
            mix(connection.from.node_id) ^
            (mix(connection.from.pin_id) << 1U) ^
            (mix(connection.to.node_id) << 2U) ^
            (mix(connection.to.pin_id) << 3U);

        if (!connection_keys.insert(key).second) {
            bool duplicate = false;
            for (std::size_t previous = 0U; previous < index; ++previous) {
                const auto& candidate = graph.connections[previous];
                if (candidate.from.node_id == connection.from.node_id &&
                    candidate.from.pin_id == connection.from.pin_id &&
                    candidate.to.node_id == connection.to.node_id &&
                    candidate.to.pin_id == connection.to.pin_id) {
                    duplicate = true;
                    break;
                }
            }
            if (duplicate) {
                add(GraphDiagnosticCode::DuplicateConnection,
                    connection.to.node_id, connection.to.pin_id, index);
            }
        }
    }

    return result;
}

} // namespace mtb::blueprint
