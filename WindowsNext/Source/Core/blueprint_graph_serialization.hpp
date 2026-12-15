#pragma once

// Strict, bounded text serialization for Blueprint GraphDocument.
// Loading is transactional: output is replaced only after full parse and validation.

#include "blueprint_graph_document.hpp"

#include <charconv>
#include <cstddef>
#include <cstdint>
#include <istream>
#include <limits>
#include <ostream>
#include <string>
#include <system_error>
#include <type_traits>
#include <utility>

namespace mtb::blueprint {

inline constexpr char graph_document_format_magic[] = "MTBBP";
inline constexpr std::uint32_t graph_document_format_version = 1U;

enum class GraphSerializationError : std::uint8_t {
    None,
    InvalidDocument,
    IoFailure,
    InvalidHeader,
    UnsupportedFormatVersion,
    InvalidNumber,
    LimitExceeded,
    InvalidEnumValue,
    InvalidBoolean,
    InvalidGraph,
    TrailingData
};

struct GraphSerializationLimits {
    GraphValidationLimits validation{};
    std::size_t max_input_bytes = 64U * 1024U * 1024U;
};

struct GraphSerializationResult {
    GraphSerializationError error = GraphSerializationError::None;

    [[nodiscard]] constexpr explicit operator bool() const noexcept
    {
        return error == GraphSerializationError::None;
    }
};

namespace serialization_detail {

inline bool read_token(
    std::istream& input,
    std::string& token,
    std::size_t& consumed,
    std::size_t max_bytes)
{
    token.clear();
    char ch = '\\0';

    while (input.get(ch)) {
        if (consumed >= max_bytes) {
            return false;
        }
        ++consumed;
        if (ch != ' ' && ch != '\\t' && ch != '\\n' &&
            ch != '\\r' && ch != '\\f' && ch != '\\v') {
            token.push_back(ch);
            break;
        }
    }

    if (token.empty()) {
        return false;
    }

    while (input.get(ch)) {
        if (consumed >= max_bytes) {
            return false;
        }
        ++consumed;
        if (ch == ' ' || ch == '\\t' || ch == '\\n' ||
            ch == '\\r' || ch == '\\f' || ch == '\\v') {
            return true;
        }
        token.push_back(ch);
    }

    return input.eof() && !token.empty();
}

template<typename UInt>
[[nodiscard]] bool read_unsigned(
    std::istream& input,
    UInt& value,
    std::size_t& consumed,
    std::size_t max_bytes)
{
    static_assert(std::is_unsigned_v<UInt>);
    std::string token;
    if (!read_token(input, token, consumed, max_bytes)) {
        return false;
    }

    UInt parsed{};
    const auto result = std::from_chars(
        token.data(), token.data() + token.size(), parsed, 10);
    if (result.ec != std::errc{} ||
        result.ptr != token.data() + token.size()) {
        return false;
    }

    value = parsed;
    return true;
}

template<typename UInt>
void write_unsigned(std::ostream& output, UInt value)
{
    output << value;
}

inline bool read_separator(
    std::istream& input,
    std::size_t& consumed,
    std::size_t max_bytes)
{
    input >> std::ws;
    if (!input || input.eof()) {
        return false;
    }
    // Whitespace is consumed by formatted extraction. The token reader counts
    // token bytes; account conservatively for one separator per field.
    if (consumed >= max_bytes) {
        return false;
    }
    ++consumed;
    return true;
}

} // namespace serialization_detail

[[nodiscard]] inline GraphSerializationResult save_graph_document(
    std::ostream& output,
    const GraphDocument& graph,
    const GraphSerializationLimits& limits = {})
{
    if (!validate_graph(graph, limits.validation).valid()) {
        return {GraphSerializationError::InvalidDocument};
    }

    output << graph_document_format_magic << ' '
           << graph_document_format_version << ' '
           << graph.schema_version << ' '
           << graph.id << ' '
           << graph.nodes.size() << ' '
           << graph.connections.size() << '\n';

    for (const auto& node : graph.nodes) {
        output << node.id << ' ' << node.type_id << ' '
               << node.pins.size() << '\n';
        for (const auto& pin : node.pins) {
            output << pin.id << ' '
                   << static_cast<unsigned>(pin.direction) << ' '
                   << static_cast<unsigned>(pin.type) << ' '
                   << (pin.required ? 1 : 0) << '\n';
        }
    }

    for (const auto& connection : graph.connections) {
        output << connection.from.node_id << ' '
               << connection.from.pin_id << ' '
               << connection.to.node_id << ' '
               << connection.to.pin_id << '\n';
    }

    return output
        ? GraphSerializationResult{}
        : GraphSerializationResult{GraphSerializationError::IoFailure};
}

[[nodiscard]] inline GraphSerializationResult load_graph_document(
    std::istream& input,
    GraphDocument& output,
    const GraphSerializationLimits& limits = {})
{
    using serialization_detail::read_unsigned;

    std::size_t consumed = 0U;
    std::string magic;
    if (!serialization_detail::read_token(
            input, magic, consumed, limits.max_input_bytes)) {
        return {GraphSerializationError::IoFailure};
    }
    if (magic != graph_document_format_magic) {
        return {GraphSerializationError::InvalidHeader};
    }

    std::uint32_t format_version = 0U;
    std::uint32_t schema_version = 0U;
    std::uint64_t graph_id = 0U;
    std::uint64_t node_count = 0U;
    std::uint64_t connection_count = 0U;

    if (!read_unsigned(input, format_version, consumed, limits.max_input_bytes) ||
        !read_unsigned(input, schema_version, consumed, limits.max_input_bytes) ||
        !read_unsigned(input, graph_id, consumed, limits.max_input_bytes) ||
        !read_unsigned(input, node_count, consumed, limits.max_input_bytes) ||
        !read_unsigned(input, connection_count, consumed, limits.max_input_bytes)) {
        return {GraphSerializationError::InvalidNumber};
    }

    if (format_version != graph_document_format_version) {
        return {GraphSerializationError::UnsupportedFormatVersion};
    }

    if (node_count > limits.validation.max_nodes ||
        connection_count > limits.validation.max_connections ||
        node_count > static_cast<std::uint64_t>(
            std::numeric_limits<std::size_t>::max()) ||
        connection_count > static_cast<std::uint64_t>(
            std::numeric_limits<std::size_t>::max())) {
        return {GraphSerializationError::LimitExceeded};
    }

    GraphDocument candidate;
    candidate.schema_version = schema_version;
    candidate.id = graph_id;
    candidate.nodes.reserve(static_cast<std::size_t>(node_count));
    candidate.connections.reserve(
        static_cast<std::size_t>(connection_count));

    for (std::uint64_t n = 0U; n < node_count; ++n) {
        std::uint64_t node_id = 0U;
        std::uint32_t type_id = 0U;
        std::uint64_t pin_count = 0U;

        if (!read_unsigned(input, node_id, consumed, limits.max_input_bytes) ||
            !read_unsigned(input, type_id, consumed, limits.max_input_bytes) ||
            !read_unsigned(input, pin_count, consumed, limits.max_input_bytes)) {
            return {GraphSerializationError::InvalidNumber};
        }
        if (pin_count > limits.validation.max_pins_per_node ||
            pin_count > static_cast<std::uint64_t>(
                std::numeric_limits<std::size_t>::max())) {
            return {GraphSerializationError::LimitExceeded};
        }

        GraphNode node;
        node.id = node_id;
        node.type_id = type_id;
        node.pins.reserve(static_cast<std::size_t>(pin_count));

        for (std::uint64_t p = 0U; p < pin_count; ++p) {
            std::uint64_t pin_id = 0U;
            unsigned direction = 0U;
            unsigned type = 0U;
            unsigned required = 0U;

            if (!read_unsigned(input, pin_id, consumed, limits.max_input_bytes) ||
                !read_unsigned(input, direction, consumed, limits.max_input_bytes) ||
                !read_unsigned(input, type, consumed, limits.max_input_bytes) ||
                !read_unsigned(input, required, consumed, limits.max_input_bytes)) {
                return {GraphSerializationError::InvalidNumber};
            }
            if (direction > static_cast<unsigned>(PinDirection::Output) ||
                type > static_cast<unsigned>(PinType::Any)) {
                return {GraphSerializationError::InvalidEnumValue};
            }
            if (required > 1U) {
                return {GraphSerializationError::InvalidBoolean};
            }

            node.pins.push_back({
                pin_id,
                static_cast<PinDirection>(direction),
                static_cast<PinType>(type),
                required == 1U
            });
        }

        candidate.nodes.push_back(std::move(node));
    }

    for (std::uint64_t c = 0U; c < connection_count; ++c) {
        GraphConnection connection;
        if (!read_unsigned(input, connection.from.node_id, consumed,
                           limits.max_input_bytes) ||
            !read_unsigned(input, connection.from.pin_id, consumed,
                           limits.max_input_bytes) ||
            !read_unsigned(input, connection.to.node_id, consumed,
                           limits.max_input_bytes) ||
            !read_unsigned(input, connection.to.pin_id, consumed,
                           limits.max_input_bytes)) {
            return {GraphSerializationError::InvalidNumber};
        }
        candidate.connections.push_back(connection);
    }

    std::string trailing;
    if (serialization_detail::read_token(
            input, trailing, consumed, limits.max_input_bytes)) {
        return {GraphSerializationError::TrailingData};
    }
    if (!input.eof()) {
        return {GraphSerializationError::LimitExceeded};
    }

    if (!validate_graph(candidate, limits.validation).valid()) {
        return {GraphSerializationError::InvalidGraph};
    }

    output = std::move(candidate);
    return {};
}

} // namespace mtb::blueprint
