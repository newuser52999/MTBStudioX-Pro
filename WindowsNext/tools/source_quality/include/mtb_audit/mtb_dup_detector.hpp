#pragma once
// Section 1: duplicate code.
//
// Finds runs of at least `min_tokens` tokens that occur more than once.
// Exact: same token text. Renamed: same structure with identifiers, numbers
// and literals replaced (Type-2 clones). Every window-hash match is confirmed
// token by token before it counts, so a hash collision cannot produce a false
// duplicate. Matches are extended to their full length, overlapping matches
// are merged and the number of reported pairs is capped.
//
// GPU (HIP) acceleration was proposed for this section. It is not built: the
// CPU pass over the whole engine takes well under a second (see the benchmark),
// so it would add a dependency without a real gain.
#include "mtb_audit_common.hpp"

#include <map>
#include <tuple>
#include <unordered_map>

namespace mtb::audit::duplicates {

struct Options {
    std::size_t min_tokens = 100;
    std::uint32_t min_lines = 10;
    std::size_t max_bucket = 256;        // positions kept per window hash
    std::size_t max_pairs = 2000;        // reported pairs (largest first)
    bool include_renamed = true;
    bool skip_third_party = true;
    // Replaceable for tests that force collisions. Receives the normalized
    // token ids of one window.
    std::uint64_t (*window_hash)(const std::uint64_t* ids, std::size_t count) = nullptr;
};

struct Region { std::uint32_t file; std::uint32_t first_token; std::uint32_t tokens; };
struct Pair {
    Region a, b;
    bool exact;
    std::uint32_t a_first_line, a_last_line, b_first_line, b_last_line;
};
struct Result {
    std::vector<Pair> pairs;
    std::uint64_t duplicated_lines = 0;     // lines in the second copy of each pair
    std::uint64_t hash_collisions_rejected = 0;
    std::uint64_t buckets_capped = 0;
    bool pairs_truncated = false;
};

namespace detail {
// Tokens that take part: everything except preprocessor lines.
struct Stream {
    std::vector<std::uint32_t> index;      // positions in the file's token list
    std::vector<std::uint64_t> exact_id;
    std::vector<std::uint64_t> shape_id;
};
inline std::uint64_t mix(std::uint64_t h) noexcept {
    h ^= h >> 33; h *= 0xff51afd7ed558ccdULL; h ^= h >> 33; h *= 0xc4ceb9fe1a85ec53ULL; h ^= h >> 33;
    return h;
}
inline std::uint64_t default_window_hash(const std::uint64_t* ids, std::size_t n) {
    std::uint64_t h = 0x9e3779b97f4a7c15ULL;
    for (std::size_t i = 0; i < n; ++i) h = mix(h ^ ids[i]) + 0x9e3779b97f4a7c15ULL;
    return h;
}
} // namespace detail

inline Result find(const LexedSet& lexed, const Options& opt, const CancelToken* cancel = nullptr) {
    using namespace detail;
    const auto& set = *lexed.sources;
    Result r;
    const std::size_t W = std::max<std::size_t>(opt.min_tokens, 8);
    auto window_hash = opt.window_hash ? opt.window_hash : &default_window_hash;

    std::vector<Stream> streams(set.size());
    for (std::size_t f = 0; f < set.size(); ++f) {
        if (opt.skip_third_party && is_third_party(set[f].path)) continue;   // vendored code is not ours to merge
        const auto& toks = lexed.tokens[f];
        auto& st = streams[f];
        for (std::uint32_t t = 0; t < toks.size(); ++t) {
            const auto& tok = toks[t];
            if (tok.kind == TokenKind::Preprocessor) continue;
            const auto text = tok.text(set[f]);
            const auto exact = mtb::hash::fnv1a64(text);
            std::uint64_t shape = exact;
            if (tok.kind == TokenKind::Identifier) shape = 1;
            else if (tok.kind == TokenKind::Number) shape = 2;
            else if (tok.kind == TokenKind::String) shape = 3;
            else if (tok.kind == TokenKind::Char) shape = 4;
            // Keywords keep their identity in the shape stream.
            static constexpr std::string_view keywords[] = {"if", "else", "for", "while", "do", "switch", "case", "return",
                "break", "continue", "class", "struct", "enum", "namespace", "template", "typename", "const", "constexpr",
                "static", "inline", "auto", "void", "bool", "int", "unsigned", "char", "double", "float", "public",
                "private", "protected", "virtual", "override", "noexcept", "try", "catch", "throw", "new", "delete",
                "using", "true", "false", "nullptr", "this", "operator", "sizeof", "default"};
            if (tok.kind == TokenKind::Identifier)
                for (auto k : keywords) if (text == k) { shape = exact; break; }
            st.index.push_back(t);
            st.exact_id.push_back(exact);
            st.shape_id.push_back(shape);
        }
    }

    struct Pos { std::uint32_t file, at; };
    std::vector<Pair> raw;
    auto run = [&](bool shape) {
        std::unordered_map<std::uint64_t, std::vector<Pos>> buckets;
        for (std::uint32_t f = 0; f < streams.size(); ++f) {
            const auto& ids = shape ? streams[f].shape_id : streams[f].exact_id;
            if (ids.size() < W) continue;
            for (std::uint32_t p = 0; p + W <= ids.size(); ++p) {
                auto& b = buckets[window_hash(ids.data() + p, W)];
                if (b.size() < opt.max_bucket) b.push_back({f, p});
                else if (b.size() == opt.max_bucket) { ++r.buckets_capped; b.push_back({f, p}); }
            }
            if (cancel && cancel->cancelled()) return;
        }
        auto same = [&](const Pos& x, const Pos& y, std::size_t k) {
            const auto& a = shape ? streams[x.file].shape_id : streams[x.file].exact_id;
            const auto& b = shape ? streams[y.file].shape_id : streams[y.file].exact_id;
            return a[x.at + k] == b[y.at + k];
        };
        for (auto& [h, positions] : buckets) {
            (void)h;
            if (positions.size() < 2) continue;
            const auto n = std::min(positions.size(), opt.max_bucket);
            for (std::size_t i = 0; i < n; ++i) {
                for (std::size_t j = i + 1; j < n; ++j) {
                    auto x = positions[i], y = positions[j];
                    if (x.file == y.file && (y.at < x.at + W && x.at < y.at + W)) continue;   // overlaps itself
                    // Only start at the left edge of a match.
                    if (x.at > 0 && y.at > 0 && same({x.file, x.at - 1}, {y.file, y.at - 1}, 0)) continue;
                    std::size_t k = 0;
                    while (k < W && same(x, y, k)) ++k;
                    if (k < W) { ++r.hash_collisions_rejected; continue; }
                    const auto& ax = streams[x.file], &ay = streams[y.file];
                    while (x.at + k < ax.index.size() && y.at + k < ay.index.size() && same(x, y, k)) {
                        if (x.file == y.file && x.at + k >= y.at) break;
                        ++k;
                    }
                    bool exact = true;
                    if (shape) for (std::size_t q = 0; q < k && exact; ++q)
                        exact = ax.exact_id[x.at + q] == ay.exact_id[y.at + q];
                    if (shape && exact) continue;   // the exact pass reports it
                    if (std::tie(y.file, y.at) < std::tie(x.file, x.at)) std::swap(x, y);
                    const auto& tx = lexed.tokens[x.file]; const auto& ty = lexed.tokens[y.file];
                    const auto& sx = streams[x.file]; const auto& sy = streams[y.file];
                    Pair p{};
                    p.a = {x.file, sx.index[x.at], static_cast<std::uint32_t>(k)};
                    p.b = {y.file, sy.index[y.at], static_cast<std::uint32_t>(k)};
                    p.exact = !shape;
                    p.a_first_line = tx[sx.index[x.at]].line; p.a_last_line = tx[sx.index[x.at + k - 1]].line;
                    p.b_first_line = ty[sy.index[y.at]].line; p.b_last_line = ty[sy.index[y.at + k - 1]].line;
                    if (p.a_last_line - p.a_first_line + 1 < opt.min_lines) continue;
                    raw.push_back(p);
                }
                if (cancel && cancel->cancelled()) return;
            }
        }
    };
    run(false);
    if (opt.include_renamed) run(true);

    // Merge pairs that describe the same two regions (same files, same offset
    // between them, overlapping spans).
    std::sort(raw.begin(), raw.end(), [](const Pair& p, const Pair& q) {
        return std::tie(p.a.file, p.b.file, p.a.first_token, p.b.first_token) <
               std::tie(q.a.file, q.b.file, q.a.first_token, q.b.first_token);
    });
    std::vector<Pair> merged;
    for (const auto& p : raw) {
        if (!merged.empty()) {
            auto& m = merged.back();
            const auto dm = static_cast<std::int64_t>(m.b.first_token) - m.a.first_token;
            const auto dp = static_cast<std::int64_t>(p.b.first_token) - p.a.first_token;
            if (m.a.file == p.a.file && m.b.file == p.b.file && dm == dp &&
                p.a.first_token <= m.a.first_token + m.a.tokens) {
                const auto end = std::max(m.a.first_token + m.a.tokens, p.a.first_token + p.a.tokens);
                m.a.tokens = m.b.tokens = end - m.a.first_token;
                m.a_last_line = std::max(m.a_last_line, p.a_last_line);
                m.b_last_line = std::max(m.b_last_line, p.b_last_line);
                m.exact = m.exact && p.exact;
                continue;
            }
        }
        merged.push_back(p);
    }
    std::stable_sort(merged.begin(), merged.end(), [](const Pair& p, const Pair& q) { return p.a.tokens > q.a.tokens; });
    if (merged.size() > opt.max_pairs) { merged.resize(opt.max_pairs); r.pairs_truncated = true; }
    Counter lines;
    for (const auto& p : merged) lines.add(p.b_last_line - p.b_first_line + 1);
    r.duplicated_lines = lines.value;
    r.pairs = std::move(merged);
    return r;
}

inline SectionResult run(const LexedSet& lexed, const Options& opt = {}, const CancelToken* cancel = nullptr) {
    SectionResult out;
    out.section = "duplicates";
    const auto& set = *lexed.sources;
    const auto r = find(lexed, opt, cancel);
    for (const auto& p : r.pairs) {
        Finding f;
        f.section = "duplicates";
        f.rule = p.exact ? "duplicate.exact" : "duplicate.renamed";
        // A match that overlaps itself in one file is a repeating pattern (a
        // table of one-line wrappers), not a copied block: Advisory.
        const bool self_overlap = p.a.file == p.b.file && p.b_first_line <= p.a_last_line + 1;
        f.severity = p.a.tokens >= 400 && !self_overlap ? Severity::Warning : Severity::Advisory;
        f.confidence = Confidence::Verified;   // compared token by token
        f.file = set[p.b.file].path;
        f.line = p.b_first_line;
        f.message = std::string(p.exact ? "Same code as " : "Same structure, different names, as ") +
                    set[p.a.file].path + ":" + std::to_string(p.a_first_line) + "-" + std::to_string(p.a_last_line);
        f.evidence = std::to_string(p.a.tokens) + " tokens, lines " + std::to_string(p.b_first_line) + "-" +
                     std::to_string(p.b_last_line);
        out.findings.add(std::move(f));
    }
    out.metric("pairs", r.pairs.size());
    out.metric("duplicated_lines", r.duplicated_lines);
    out.metric("hash_collisions_rejected", r.hash_collisions_rejected);
    out.metric("buckets_capped", r.buckets_capped);
    out.status = cancel && cancel->cancelled() ? RunStatus::Cancelled
               : (r.pairs_truncated || r.buckets_capped) ? RunStatus::Partial : RunStatus::Complete;
    if (r.pairs_truncated) out.status_reason = "more pairs than max_pairs; the largest are kept";
    else if (r.buckets_capped) out.status_reason = "some very repetitive windows were capped";
    return out;
}

} // namespace mtb::audit::duplicates
