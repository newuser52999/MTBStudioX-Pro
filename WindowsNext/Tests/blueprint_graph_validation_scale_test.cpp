// Blueprint graph validation must stay fast on large and damaged graphs.
// validate_graph found both ends of every connection by scanning all nodes and
// then all pins of each node, and a repeated connection rescanned the earlier
// connections from the start. A graph within the loader's limits (100,000
// nodes, 500,000 connections, 4,096 pins a node, 64 MB) therefore cost up to
// connections x nodes lookups: Blueprint Studio stopped responding for many
// minutes opening such a file. This test checks:
//  1. the diagnostics are exactly those of the old scanning validator, in the
//     same order, over many random small graphs with duplicate ids, missing
//     ends, wrong directions, incompatible types and repeated connections;
//  2. 250,000 links between two 4,096-pin nodes followed by 250,000 copies of
//     the last one are refused quickly, the open graph kept;
//  3. a graph at the node limit with 500,000 connections across it, and a node
//     with the maximum pin count, validates quickly and saves and loads back.
#include "../Source/Core/blueprint_graph_serialization.hpp"

#include <cassert>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <random>
#include <sstream>
#include <string>
#include <vector>

using namespace mtb::blueprint;

namespace {

// The validator as it was before the indexed lookups (971cf54..fe90d44),
// kept here as the reference for which diagnostics a graph gets.
GraphValidationResult reference_validate(const GraphDocument& graph,
                                         const GraphValidationLimits& limits = {})
{
    GraphValidationResult result;
    const auto add = [&result](GraphDiagnosticCode code, NodeId node = 0U,
                               PinId pin = 0U, std::size_t connection = 0U) {
        result.diagnostics.push_back({code, node, pin, connection});
    };
    if (graph.schema_version != current_graph_schema_version)
        add(GraphDiagnosticCode::UnsupportedSchemaVersion);
    if (graph.id == 0U) add(GraphDiagnosticCode::InvalidGraphId);
    if (graph.nodes.size() > limits.max_nodes ||
        graph.connections.size() > limits.max_connections) {
        add(GraphDiagnosticCode::GraphLimitExceeded);
        return result;
    }
    std::vector<NodeId> seen_nodes;
    for (const auto& node : graph.nodes) {
        if (node.id == 0U) add(GraphDiagnosticCode::InvalidNodeId, node.id);
        else {
            bool dup = false;
            for (auto id : seen_nodes) dup = dup || id == node.id;
            if (dup) add(GraphDiagnosticCode::DuplicateNodeId, node.id);
            else seen_nodes.push_back(node.id);
        }
        if (node.type_id == 0U) add(GraphDiagnosticCode::InvalidNodeType, node.id);
        if (node.pins.size() > limits.max_pins_per_node) {
            add(GraphDiagnosticCode::InvalidPinId, node.id);
            continue;
        }
        std::vector<PinId> seen_pins;
        for (const auto& pin : node.pins) {
            if (pin.id == 0U) add(GraphDiagnosticCode::InvalidPinId, node.id, pin.id);
            else {
                bool dup = false;
                for (auto id : seen_pins) dup = dup || id == pin.id;
                if (dup) add(GraphDiagnosticCode::DuplicatePinId, node.id, pin.id);
                else seen_pins.push_back(pin.id);
            }
            const bool valid_direction = pin.direction == PinDirection::Input ||
                                         pin.direction == PinDirection::Output;
            const bool valid_type = pin.type >= PinType::Execution && pin.type <= PinType::Any;
            if (!valid_direction || !valid_type)
                add(GraphDiagnosticCode::InvalidPinDefinition, node.id, pin.id);
        }
    }
    const auto find_node = [&](NodeId id) -> const GraphNode* {
        for (const auto& n : graph.nodes) if (n.id == id) return &n;
        return nullptr;
    };
    const auto find_pin = [](const GraphNode& n, PinId id) -> const GraphPin* {
        for (const auto& p : n.pins) if (p.id == id) return &p;
        return nullptr;
    };
    for (std::size_t index = 0U; index < graph.connections.size(); ++index) {
        const auto& c = graph.connections[index];
        const auto* from_node = find_node(c.from.node_id);
        const auto* to_node = find_node(c.to.node_id);
        if (!from_node || !to_node) {
            add(GraphDiagnosticCode::InvalidConnectionEndpoint,
                !from_node ? c.from.node_id : c.to.node_id, 0U, index);
            continue;
        }
        const auto* from_pin = find_pin(*from_node, c.from.pin_id);
        const auto* to_pin = find_pin(*to_node, c.to.pin_id);
        if (!from_pin || !to_pin) {
            add(GraphDiagnosticCode::InvalidConnectionEndpoint,
                !from_pin ? c.from.node_id : c.to.node_id,
                !from_pin ? c.from.pin_id : c.to.pin_id, index);
            continue;
        }
        if (from_pin->direction != PinDirection::Output ||
            to_pin->direction != PinDirection::Input) {
            add(GraphDiagnosticCode::WrongConnectionDirection,
                c.from.node_id, c.from.pin_id, index);
            continue;
        }
        const bool compatible = from_pin->type == PinType::Any ||
                                to_pin->type == PinType::Any ||
                                from_pin->type == to_pin->type;
        if (!compatible)
            add(GraphDiagnosticCode::IncompatiblePinTypes, c.to.node_id, c.to.pin_id, index);
        for (std::size_t previous = 0U; previous < index; ++previous) {
            const auto& p = graph.connections[previous];
            if (p.from.node_id == c.from.node_id && p.from.pin_id == c.from.pin_id &&
                p.to.node_id == c.to.node_id && p.to.pin_id == c.to.pin_id) {
                add(GraphDiagnosticCode::DuplicateConnection, c.to.node_id, c.to.pin_id, index);
                break;
            }
        }
    }
    return result;
}

bool same(const GraphValidationResult& a, const GraphValidationResult& b)
{
    if (a.diagnostics.size() != b.diagnostics.size()) return false;
    for (std::size_t i = 0; i < a.diagnostics.size(); ++i) {
        const auto& x = a.diagnostics[i];
        const auto& y = b.diagnostics[i];
        if (x.code != y.code || x.node_id != y.node_id || x.pin_id != y.pin_id ||
            x.connection_index != y.connection_index) return false;
    }
    return true;
}

double seconds_since(std::chrono::steady_clock::time_point start)
{
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
}

// Small ids so collisions (duplicate nodes, pins, connections) are common.
GraphDocument random_graph(std::mt19937_64& rng)
{
    auto pick = [&](std::uint64_t n) { return std::uniform_int_distribution<std::uint64_t>(0, n)(rng); };
    GraphDocument g;
    g.id = pick(8) ? 1 + pick(5) : 0;
    g.schema_version = pick(20) ? current_graph_schema_version : 2;
    const auto nodes = pick(7);
    for (std::uint64_t n = 0; n < nodes; ++n) {
        GraphNode node;
        node.id = pick(6);
        node.type_id = static_cast<std::uint32_t>(pick(3));
        const auto pins = pick(pick(10) ? 4 : 6);
        for (std::uint64_t p = 0; p < pins; ++p) {
            GraphPin pin;
            pin.id = pick(5);
            pin.direction = pick(1) ? PinDirection::Output : PinDirection::Input;
            pin.type = static_cast<PinType>(pick(10) ? pick(7) : 3 + pick(1));
            if (!pick(60)) pin.type = static_cast<PinType>(8 + pick(3)); // out of range
            if (!pick(60)) pin.direction = static_cast<PinDirection>(2);
            pin.required = pick(1) == 1;
            node.pins.push_back(pin);
        }
        g.nodes.push_back(std::move(node));
    }
    const auto connections = pick(12);
    for (std::uint64_t c = 0; c < connections; ++c) {
        GraphConnection connection;
        // Mostly ends on real nodes and pins, sometimes anything.
        const auto end = [&]() -> GraphEndpoint {
            if (g.nodes.empty() || !pick(5)) return {pick(7), pick(6)};
            const auto& n = g.nodes[pick(g.nodes.size() - 1)];
            if (n.pins.empty() || !pick(8)) return {n.id, pick(6)};
            return {n.id, n.pins[pick(n.pins.size() - 1)].id};
        };
        connection.from = end();
        connection.to = end();
        if (!g.connections.empty() && !pick(4)) connection = g.connections[pick(g.connections.size() - 1)];
        g.connections.push_back(connection);
    }
    return g;
}

void matches_reference_on_random_graphs()
{
    std::mt19937_64 rng(0x5eedb1u);
    GraphValidationLimits tight;
    tight.max_nodes = 6;
    tight.max_connections = 11;
    tight.max_pins_per_node = 5;
    std::size_t valid = 0, duplicates = 0, endpoints = 0, directions = 0, types = 0;
    for (int round = 0; round < 20000; ++round) {
        const auto graph = random_graph(rng);
        for (const auto& limits : {GraphValidationLimits{}, tight}) {
            const auto expected = reference_validate(graph, limits);
            const auto actual = validate_graph(graph, limits);
            if (!same(expected, actual)) {
                std::fprintf(stderr, "round %d: %zu diagnostics, reference %zu\n", round,
                             actual.diagnostics.size(), expected.diagnostics.size());
                assert(false);
            }
        }
        const auto r = validate_graph(graph);
        if (r.valid()) ++valid;
        for (const auto& d : r.diagnostics) {
            duplicates += d.code == GraphDiagnosticCode::DuplicateConnection;
            endpoints += d.code == GraphDiagnosticCode::InvalidConnectionEndpoint;
            directions += d.code == GraphDiagnosticCode::WrongConnectionDirection;
            types += d.code == GraphDiagnosticCode::IncompatiblePinTypes;
        }
    }
    std::fprintf(stderr, "random graphs: %zu valid, %zu duplicate, %zu endpoint, %zu direction, %zu type diagnostics\n",
                valid, duplicates, endpoints, directions, types);
    assert(valid > 100 && duplicates > 100 && endpoints > 100 && directions > 100 && types > 100);
}

// Two nodes with 4096 pins each: node 1's even pins are outputs, node 2's odd
// pins inputs. `distinct` different links, then `repeats` copies of the last.
std::string duplicate_link_file(std::size_t distinct, std::size_t repeats)
{
    const GraphValidationLimits defaults;
    const std::size_t pins = defaults.max_pins_per_node;
    std::string text = "MTBBP 1 1 7 2 " + std::to_string(distinct + repeats) + "\n";
    for (int node = 1; node <= 2; ++node) {
        text += std::to_string(node) + " 1 " + std::to_string(pins) + "\n";
        for (std::size_t p = 1; p <= pins; ++p)
            text += std::to_string(p) + (p % 2 ? " 0" : " 1") + " 2 0\n";
    }
    std::string last;
    for (std::size_t i = 0; i < distinct; ++i) {
        const std::size_t from = 2 * (1 + i % (pins / 2));
        const std::size_t to = 2 * (1 + (i / (pins / 2)) % (pins / 2)) - 1;
        last = "1 " + std::to_string(from) + " 2 " + std::to_string(to) + "\n";
        text += last;
    }
    for (std::size_t i = 0; i < repeats; ++i) text += last;
    return text;
}

void many_duplicate_connections_are_refused_quickly()
{
    const GraphValidationLimits defaults;
    const std::size_t half = defaults.max_connections / 2;
    const auto text = duplicate_link_file(half, defaults.max_connections - half);
    assert(text.size() < 16u * 1024 * 1024);
    GraphDocument kept;
    kept.id = 99;
    const auto start = std::chrono::steady_clock::now();
    std::istringstream input(text);
    const auto result = load_graph_document(input, kept);
    const double took = seconds_since(start);
    std::fprintf(stderr, "%zu links then %zu copies of the last refused in %.2f s (%zu bytes)\n",
                 half, defaults.max_connections - half, took, text.size());
    assert(result.error == GraphSerializationError::InvalidGraph);
    assert(kept.id == 99 && kept.nodes.empty()); // the open graph is kept
    assert(took < 10.0);

    // Without the copies it loads.
    std::istringstream distinct(duplicate_link_file(half, 0));
    GraphDocument all;
    assert(load_graph_document(distinct, all));
    assert(all.connections.size() == half);

    // The same graph with the link once loads; validation reports each copy.
    std::istringstream once(duplicate_link_file(1, 0));
    GraphDocument loaded;
    assert(load_graph_document(once, loaded));
    assert(loaded.connections.size() == 1);
    loaded.connections.resize(5, loaded.connections[0]);
    const auto diagnostics = validate_graph(loaded);
    assert(diagnostics.diagnostics.size() == 4);
    for (std::size_t i = 0; i < 4; ++i) {
        assert(diagnostics.diagnostics[i].code == GraphDiagnosticCode::DuplicateConnection);
        assert(diagnostics.diagnostics[i].connection_index == i + 1);
        assert(diagnostics.diagnostics[i].node_id == 2 && diagnostics.diagnostics[i].pin_id == 1);
    }
}

void graph_at_the_limits_validates_quickly()
{
    const GraphValidationLimits defaults;
    GraphDocument graph;
    graph.id = 42;
    graph.nodes.reserve(defaults.max_nodes);
    // Node ids out of order, so a lookup cannot rely on position.
    for (std::size_t i = 0; i < defaults.max_nodes; ++i) {
        GraphNode node;
        node.id = static_cast<NodeId>((i * 7919u) % defaults.max_nodes + 1);
        node.type_id = 1;
        node.pins = {{1, PinDirection::Input, PinType::Integer, false},
                     {2, PinDirection::Output, PinType::Integer, false},
                     {3, PinDirection::Output, PinType::Any, false},
                     {4, PinDirection::Input, PinType::Any, false},
                     {5, PinDirection::Output, PinType::Float, false}};
        graph.nodes.push_back(std::move(node));
    }
    // A last node with the most pins allowed, linked at its far end.
    GraphNode wide;
    wide.id = defaults.max_nodes + 1;
    wide.type_id = 2;
    for (std::size_t p = defaults.max_pins_per_node; p > 0; --p)
        wide.pins.push_back({static_cast<PinId>(p), p % 2 ? PinDirection::Input : PinDirection::Output,
                             PinType::Any, false});
    graph.nodes.push_back(std::move(wide));
    graph.nodes.erase(graph.nodes.begin()); // back under the node limit
    std::mt19937_64 rng(7);
    std::uniform_int_distribution<NodeId> node(1, defaults.max_nodes);
    const NodeId removed = 1; // the first node, id (0 * 7919) % max + 1, was erased
    graph.connections.reserve(defaults.max_connections);
    for (std::size_t i = 0; graph.connections.size() + 1 < defaults.max_connections; ++i) {
        const NodeId a = node(rng), b = node(rng);
        if (a == removed || b == removed) continue;
        const PinId from = i % 3 == 0 ? 2 : (i % 3 == 1 ? 3 : 5);
        const PinId to = from == 5 ? 4 : (i % 2 ? 1 : 4);
        graph.connections.push_back({{a, from}, {b, to}});
    }
    graph.connections.push_back({{defaults.max_nodes + 1, 2}, {defaults.max_nodes + 1, 1}});

    auto start = std::chrono::steady_clock::now();
    auto result = validate_graph(graph);
    double took = seconds_since(start);
    std::size_t duplicates = 0;
    for (const auto& d : result.diagnostics) {
        assert(d.code == GraphDiagnosticCode::DuplicateConnection);
        ++duplicates;
    }
    std::fprintf(stderr, "100000 nodes, %zu connections validated in %.2f s (%zu duplicates)\n",
                graph.connections.size(), took, duplicates);
    assert(took < 10.0);

    // Drop the repeats, then the graph round-trips through a file.
    GraphDocument unique = graph;
    unique.connections.clear();
    {
        std::vector<bool> dup(graph.connections.size(), false);
        for (const auto& d : result.diagnostics) dup[d.connection_index] = true;
        for (std::size_t i = 0; i < graph.connections.size(); ++i)
            if (!dup[i]) unique.connections.push_back(graph.connections[i]);
    }
    assert(validate_graph(unique).valid());
    std::ostringstream out;
    assert(save_graph_document(out, unique));
    start = std::chrono::steady_clock::now();
    std::istringstream in(out.str());
    GraphDocument back;
    assert(load_graph_document(in, back));
    took = seconds_since(start);
    std::fprintf(stderr, "saved %zu bytes, loaded back in %.2f s\n", out.str().size(), took);
    assert(took < 15.0);
    assert(back.nodes.size() == unique.nodes.size() && back.connections.size() == unique.connections.size());
    assert(back.nodes.back().pins.size() == defaults.max_pins_per_node);
    assert(back.connections.back().from.node_id == defaults.max_nodes + 1);
}

} // namespace

int main()
{
    matches_reference_on_random_graphs();
    many_duplicate_connections_are_refused_quickly();
    graph_at_the_limits_validates_quickly();
    std::puts("blueprint_graph_validation_scale_test passed");
    return 0;
}
