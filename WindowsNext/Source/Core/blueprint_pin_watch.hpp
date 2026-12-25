#pragma once
// Blueprint Studio watch list (Qt-free): data output pins the user chose to
// follow while a graph runs, with the last value read from the executor.
//
// - Entries are kept sorted by (node, pin); ids of 0, duplicates and entries
//   past the limit are refused.
// - Only data outputs can be watched (execution pins carry no value).
// - refresh() asks a reader for each pin's current value; an entry is
//   "changed" when the value differs from the previous refresh (the first
//   value seen counts as a change). A reader that has no value leaves the
//   entry as it was, so a value survives a pause or stop.
// - prune() drops entries whose node or pin left the graph (undo, delete).
// - format_watch_value() gives a short, valid UTF-8 text for any Value.
#include "blueprint_executor.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <optional>
#include <string>
#include <tuple>
#include <vector>

namespace mtb::blueprint {

struct PinWatch {
    NodeId node = 0;
    PinId pin = 0;
    Value value;
    bool has_value = false;
    bool changed = false;          // differs from the previous refresh
    std::uint64_t changes = 0;     // refreshes that brought a new value
};

// True when `pin` on `node` exists in `doc` and is a data output.
[[nodiscard]] inline bool is_watchable(const GraphDocument& doc, NodeId node, PinId pin)
{
    const auto* n = detail::find_node(doc, node);
    if (n == nullptr) return false;
    const auto* p = detail::find_pin(*n, pin);
    return p != nullptr && p->direction == PinDirection::Output && p->type != PinType::Execution;
}

class PinWatchList {
public:
    static constexpr std::size_t default_limit = 64;
    explicit PinWatchList(std::size_t limit = default_limit) : limit_(limit) {}

    [[nodiscard]] const std::vector<PinWatch>& entries() const noexcept { return entries_; }
    [[nodiscard]] std::size_t size() const noexcept { return entries_.size(); }
    [[nodiscard]] bool empty() const noexcept { return entries_.empty(); }
    [[nodiscard]] std::size_t limit() const noexcept { return limit_; }

    [[nodiscard]] bool contains(NodeId node, PinId pin) const { return find(node, pin) != entries_.end(); }
    [[nodiscard]] const PinWatch* get(NodeId node, PinId pin) const
    {
        const auto it = find(node, pin);
        return it == entries_.end() ? nullptr : &*it;
    }

    // Adds one pin (not checked against a graph; see add_outputs).
    bool add(NodeId node, PinId pin)
    {
        if (node == 0 || pin == 0 || entries_.size() >= limit_) return false;
        const auto at = lower(node, pin);
        if (at != entries_.end() && at->node == node && at->pin == pin) return false;
        PinWatch w;
        w.node = node;
        w.pin = pin;
        entries_.insert(at, std::move(w));
        return true;
    }
    bool remove(NodeId node, PinId pin)
    {
        const auto it = find(node, pin);
        if (it == entries_.end()) return false;
        entries_.erase(it);
        return true;
    }

    // Data outputs of `node` in `doc`, in pin order.
    [[nodiscard]] static std::vector<PinId> data_outputs(const GraphDocument& doc, NodeId node)
    {
        std::vector<PinId> out;
        if (const auto* n = detail::find_node(doc, node))
            for (const auto& p : n->pins)
                if (p.direction == PinDirection::Output && p.type != PinType::Execution) out.push_back(p.id);
        std::sort(out.begin(), out.end());
        out.erase(std::unique(out.begin(), out.end()), out.end());
        return out;
    }
    // True when the node has data outputs and every one is watched.
    [[nodiscard]] bool watches_node(const GraphDocument& doc, NodeId node) const
    {
        const auto pins = data_outputs(doc, node);
        if (pins.empty()) return false;
        return std::all_of(pins.begin(), pins.end(), [&](PinId p) { return contains(node, p); });
    }
    // Watches every data output of the node. All or nothing: when they do not
    // all fit under the limit nothing is added. Returns the number added.
    std::size_t add_outputs(const GraphDocument& doc, NodeId node)
    {
        std::vector<PinId> missing;
        for (const PinId p : data_outputs(doc, node))
            if (!contains(node, p)) missing.push_back(p);
        if (missing.empty() || entries_.size() + missing.size() > limit_) return 0;
        for (const PinId p : missing) add(node, p);
        return missing.size();
    }
    std::size_t remove_node(NodeId node)
    {
        const auto before = entries_.size();
        std::erase_if(entries_, [node](const PinWatch& w) { return w.node == node; });
        return before - entries_.size();
    }
    // Watch all outputs, or stop watching them when all are watched already.
    // Returns true when the node is watched afterwards.
    bool toggle_node(const GraphDocument& doc, NodeId node)
    {
        if (watches_node(doc, node)) { remove_node(node); return false; }
        add_outputs(doc, node);
        return watches_node(doc, node);
    }

    // Drops entries that are no longer data outputs in `doc`. Returns how many.
    std::size_t prune(const GraphDocument& doc)
    {
        const auto before = entries_.size();
        std::erase_if(entries_, [&](const PinWatch& w) { return !is_watchable(doc, w.node, w.pin); });
        return before - entries_.size();
    }

    // `read(node, pin)` returns std::optional<Value>; nullopt keeps the entry.
    template <class Read>
    void refresh(Read&& read)
    {
        for (auto& w : entries_) {
            std::optional<Value> v = read(w.node, w.pin);
            if (!v) { w.changed = false; continue; }
            w.changed = !w.has_value || !(w.value == *v);
            if (w.changed) ++w.changes;
            w.value = std::move(*v);
            w.has_value = true;
        }
    }
    // A new run: entries stay, values are forgotten.
    void forget_values()
    {
        for (auto& w : entries_) { w.value = {}; w.has_value = false; w.changed = false; w.changes = 0; }
    }
    void clear() noexcept { entries_.clear(); }

private:
    using It = std::vector<PinWatch>::const_iterator;
    std::vector<PinWatch>::iterator lower(NodeId node, PinId pin)
    {
        return std::lower_bound(entries_.begin(), entries_.end(), std::make_pair(node, pin),
            [](const PinWatch& w, const std::pair<NodeId, PinId>& k) { return std::tie(w.node, w.pin) < std::tie(k.first, k.second); });
    }
    It find(NodeId node, PinId pin) const
    {
        const auto it = std::lower_bound(entries_.begin(), entries_.end(), std::make_pair(node, pin),
            [](const PinWatch& w, const std::pair<NodeId, PinId>& k) { return std::tie(w.node, w.pin) < std::tie(k.first, k.second); });
        return (it != entries_.end() && it->node == node && it->pin == pin) ? It(it) : entries_.end();
    }

    std::size_t limit_;
    std::vector<PinWatch> entries_;
};

namespace detail {
// Cuts `s` to at most `max_bytes` bytes on a UTF-8 boundary, adding "..."
// (counted in the limit) when cut. Invalid bytes become '?'.
inline std::string clip_utf8(const std::string& s, std::size_t max_bytes)
{
    std::string clean;
    clean.reserve(s.size());
    for (std::size_t i = 0; i < s.size();) {
        const auto c = static_cast<unsigned char>(s[i]);
        std::size_t len = c < 0x80 ? 1 : (c >> 5) == 0x6 ? 2 : (c >> 4) == 0xE ? 3 : (c >> 3) == 0x1E ? 4 : 0;
        bool ok = len != 0 && i + len <= s.size();
        for (std::size_t k = 1; ok && k < len; ++k) ok = (static_cast<unsigned char>(s[i + k]) & 0xC0) == 0x80;
        if (ok && len == 2) ok = c >= 0xC2;                                   // overlong
        if (ok && len == 3) {
            const auto c1 = static_cast<unsigned char>(s[i + 1]);
            ok = !(c == 0xE0 && c1 < 0xA0) && !(c == 0xED && c1 >= 0xA0);    // overlong, surrogates
        }
        if (ok && len == 4) {
            const auto c1 = static_cast<unsigned char>(s[i + 1]);
            ok = c <= 0xF4 && !(c == 0xF0 && c1 < 0x90) && !(c == 0xF4 && c1 >= 0x90);
        }
        if (!ok) { clean += '?'; ++i; continue; }
        if (len == 1 && c < 0x20) clean += ' ';                              // control characters
        else clean.append(s, i, len);
        i += len;
    }
    if (clean.size() <= max_bytes) return clean;
    const std::size_t room = max_bytes >= 3 ? max_bytes - 3 : 0;
    std::size_t cut = room;
    while (cut > 0 && (static_cast<unsigned char>(clean[cut]) & 0xC0) == 0x80) --cut;
    return clean.substr(0, cut) + std::string("...").substr(0, std::min<std::size_t>(3, max_bytes));
}
inline std::string number_text(double d)
{
    if (std::isnan(d)) return "NaN";
    if (std::isinf(d)) return d < 0 ? "-inf" : "inf";
    char buf[32];
    std::snprintf(buf, sizeof buf, "%.6g", d);
    return buf;
}
} // namespace detail

// Short text for the watch panel: "(none)", true/false, integers in full,
// floats with 6 significant digits, strings quoted, vectors as (x, y, z).
[[nodiscard]] inline std::string format_watch_value(const Value& v, std::size_t max_bytes = 80)
{
    std::string text;
    if (std::holds_alternative<std::monostate>(v)) text = "(none)";
    else if (const auto* b = std::get_if<bool>(&v)) text = *b ? "true" : "false";
    else if (const auto* i = std::get_if<std::int64_t>(&v)) text = std::to_string(*i);
    else if (const auto* d = std::get_if<double>(&v)) text = detail::number_text(*d);
    else if (const auto* s = std::get_if<std::string>(&v)) {
        // Quote first, so a cut string still shows where it began.
        const std::string body = detail::clip_utf8(*s, max_bytes >= 2 ? max_bytes - 2 : 0);
        return detail::clip_utf8("\"" + body + "\"", max_bytes);
    }
    else if (const auto* p = std::get_if<Vec3>(&v))
        text = "(" + detail::number_text(p->x) + ", " + detail::number_text(p->y) + ", " + detail::number_text(p->z) + ")";
    return detail::clip_utf8(text, max_bytes);
}

} // namespace mtb::blueprint
