#pragma once
// Find a node in a Blueprint Studio graph by what the user types.
//
// The editor gives one entry per node: its id, the node type's name and
// category as shown in the palette, and its constant value if it has one.
// search_nodes() splits the query at spaces; every word must match the name,
// the category, the whole value ("2" finds 2, not 12), or the id (written
// "12" or "#12"). Letters are
// compared without case for A-Z; other bytes (UTF-8 text) must match exactly.
//
// Results are ranked so the first hit is what a user most likely meant:
//   whole name, name start, start of a word in the name, inside the name,
//   then category, value and id only. Ties go to the lower node id, so the
//   order never depends on the graph's internal order.
// next_match() steps through the results, wrapping at either end. This
// header has no Qt.
#include "blueprint_graph_document.hpp"
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace mtb::blueprint {

struct NodeSearchEntry {
    NodeId id = 0U;
    std::string name;      // "Greater Than"
    std::string category;  // "Math"
    std::optional<std::int64_t> value;
};

enum class NodeMatchKind : std::uint8_t {
    // Lower is better.
    WholeName,
    NameStart,
    WordStart,
    InName,
    Other     // category, value or id only
};

struct NodeSearchHit {
    NodeId id = 0U;
    NodeMatchKind kind = NodeMatchKind::Other;
};

namespace search_detail {

inline char fold(char c) noexcept
{
    return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
}

inline std::string folded(std::string_view s)
{
    std::string out(s);
    for (auto& c : out) c = fold(c);
    return out;
}

inline bool is_space(char c) noexcept
{
    return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f' || c == '\v';
}

inline std::vector<std::string> words(std::string_view query)
{
    std::vector<std::string> out;
    std::size_t i = 0U;
    while (i < query.size()) {
        while (i < query.size() && is_space(query[i])) ++i;
        const std::size_t start = i;
        while (i < query.size() && !is_space(query[i])) ++i;
        if (i > start) out.push_back(folded(query.substr(start, i - start)));
    }
    return out;
}

// Best kind of match of `word` in the (folded) name, or nullopt.
inline std::optional<NodeMatchKind> name_match(const std::string& name, const std::string& word)
{
    if (name == word) return NodeMatchKind::WholeName;
    std::optional<NodeMatchKind> best;
    for (std::size_t at = name.find(word); at != std::string::npos; at = name.find(word, at + 1U)) {
        NodeMatchKind kind = NodeMatchKind::InName;
        if (at == 0U) kind = NodeMatchKind::NameStart;
        else if (is_space(name[at - 1U])) kind = NodeMatchKind::WordStart;
        if (!best || kind < *best) best = kind;
        if (kind == NodeMatchKind::NameStart) break;
    }
    return best;
}

inline bool id_match(NodeId id, const std::string& word)
{
    std::string_view digits = word;
    if (!digits.empty() && digits.front() == '#') digits.remove_prefix(1U);
    if (digits.empty()) return false;
    return std::to_string(id) == digits;
}

} // namespace search_detail

// Every query word must match; an empty or all-space query finds nothing.
[[nodiscard]] inline std::vector<NodeSearchHit> search_nodes(
    const std::vector<NodeSearchEntry>& entries, std::string_view query)
{
    using namespace search_detail;
    const auto terms = words(query);
    std::vector<NodeSearchHit> hits;
    if (terms.empty()) return hits;
    for (const auto& entry : entries) {
        if (entry.id == 0U) continue;
        const std::string name = folded(entry.name);
        const std::string category = folded(entry.category);
        const std::string value = entry.value ? std::to_string(*entry.value) : std::string();
        // The node ranks by its best name match; a word that matches only
        // elsewhere still lets the node through.
        std::optional<NodeMatchKind> rank;
        bool all = true;
        for (const auto& word : terms) {
            const auto in_name = name_match(name, word);
            const bool elsewhere = category.find(word) != std::string::npos ||
                                   (!value.empty() && value == word) ||
                                   id_match(entry.id, word);
            if (!in_name && !elsewhere) { all = false; break; }
            if (in_name && (!rank || *in_name < *rank)) rank = in_name;
        }
        if (!all) continue;
        hits.push_back({entry.id, rank.value_or(NodeMatchKind::Other)});
    }
    // An id listed twice is reported once (the better rank).
    std::sort(hits.begin(), hits.end(), [](const NodeSearchHit& a, const NodeSearchHit& b) {
        return a.id != b.id ? a.id < b.id : a.kind < b.kind;
    });
    hits.erase(std::unique(hits.begin(), hits.end(),
                           [](const NodeSearchHit& a, const NodeSearchHit& b) { return a.id == b.id; }),
               hits.end());
    std::stable_sort(hits.begin(), hits.end(), [](const NodeSearchHit& a, const NodeSearchHit& b) {
        return a.kind < b.kind;
    });
    return hits;
}

// The hit after (or before) `current`. When `current` is not among the hits,
// forward gives the first and backward the last. No hits gives 0.
[[nodiscard]] inline NodeId next_match(
    const std::vector<NodeSearchHit>& hits, NodeId current, bool forward = true) noexcept
{
    if (hits.empty()) return 0U;
    const auto it = std::find_if(hits.begin(), hits.end(),
                                 [current](const NodeSearchHit& h) { return h.id == current; });
    if (it == hits.end()) return forward ? hits.front().id : hits.back().id;
    const auto index = static_cast<std::size_t>(it - hits.begin());
    const std::size_t n = hits.size();
    return hits[forward ? (index + 1U) % n : (index + n - 1U) % n].id;
}

// 1-based position of `current` in the hits, 0 when it is not one of them.
[[nodiscard]] inline std::size_t match_position(
    const std::vector<NodeSearchHit>& hits, NodeId current) noexcept
{
    for (std::size_t i = 0U; i < hits.size(); ++i) {
        if (hits[i].id == current) return i + 1U;
    }
    return 0U;
}

} // namespace mtb::blueprint
