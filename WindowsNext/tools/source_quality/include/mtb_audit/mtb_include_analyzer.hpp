#pragma once
// Section 3: include analyzer.
//
// Reads every #include with the shared lexer (so includes inside comments or
// raw strings are never counted) and resolves it the way the compiler does:
// a quoted include first relative to the including file, then the include
// directories in order; an angled include only through the include
// directories, else it is a system or SDK header. A file is never matched by
// its base name alone. Each include records the #if conditions around it.
#include "mtb_audit_common.hpp"

#include <map>

namespace mtb::audit::includes {

struct Options {
    // Relative to the scan root, in search order.
    std::vector<std::string> include_dirs;
    // Build scripts (CMakeLists.txt, workflows). A missing include whose file
    // name appears there is produced by the build, not lost.
    std::vector<std::string> reference_texts;
};

struct Include {
    std::uint32_t file = 0;            // including file
    std::uint32_t line = 0;
    std::string spelled;               // as written, without quotes or brackets
    bool angled = false;
    bool resolved = false;
    bool via_include_dir = false;      // found through Options::include_dirs
    bool system = false;               // angled and not part of the scanned tree
    bool outside_root = false;         // exists on disk, outside the scanned folder
    bool generated = false;            // named by a build script as an output
    std::uint32_t target = 0;          // valid when resolved
    std::string condition;             // enclosing #if conditions, empty when unconditional
};

struct Model {
    std::vector<Include> includes;
    std::vector<std::vector<std::uint32_t>> by_file;   // indexes into includes
    std::vector<bool> guarded;                         // #pragma once or include guard
    std::vector<bool> has_unresolved;                  // has an unresolved quoted include
};

namespace detail {
inline std::string strip_comments(std::string_view s) {
    std::string r;
    for (std::size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '/' && i + 1 < s.size() && s[i + 1] == '/') break;
        if (s[i] == '/' && i + 1 < s.size() && s[i + 1] == '*') {
            const auto e = s.find("*/", i + 2);
            if (e == std::string_view::npos) break;
            i = e + 1;
            r.push_back(' ');
            continue;
        }
        r.push_back(s[i]);
    }
    while (!r.empty() && (r.back() == ' ' || r.back() == '\t' || r.back() == '\r' || r.back() == '\n' || r.back() == '\\')) r.pop_back();
    return r;
}
inline std::string normalize(const std::filesystem::path& p) { return generic_utf8(p.lexically_normal()); }
} // namespace detail

inline Model analyze(const LexedSet& lexed, const Options& opt) {
    const auto& set = *lexed.sources;
    Model m;
    m.by_file.resize(set.size());
    m.guarded.assign(set.size(), false);
    m.has_unresolved.assign(set.size(), false);
    std::map<std::string, std::uint32_t, std::less<>> index;
    for (std::uint32_t i = 0; i < set.size(); ++i) index.emplace(set[i].path, i);
    auto lookup = [&](const std::string& rel) -> std::optional<std::uint32_t> {
        const auto it = index.find(rel);
        if (it == index.end()) return std::nullopt;
        return it->second;
    };
    for (std::uint32_t fi = 0; fi < set.size(); ++fi) {
        const auto& f = set[fi];
        const auto& toks = lexed.tokens[fi];
        std::vector<std::string> conditions;
        std::vector<bool> is_guard;   // per open #if: true for the header guard
        bool first = true;
        std::string guard_name;
        for (std::size_t ti = 0; ti < toks.size(); ++ti) {
            const auto& tok = toks[ti];
            if (tok.kind != TokenKind::Preprocessor) { first = false; continue; }
            const auto d = parse_directive(tok.text(f));
            const auto arg = detail::strip_comments(d.argument);
            if (d.name == "pragma" && arg.starts_with("once")) m.guarded[fi] = true;
            if (d.name == "ifndef" && first && f.is_header()) {
                // Guard if the next directive defines the same name.
                for (std::size_t k = ti + 1; k < toks.size(); ++k) {
                    if (toks[k].kind != TokenKind::Preprocessor) break;
                    const auto n = parse_directive(toks[k].text(f));
                    if (n.name == "define" && detail::strip_comments(n.argument).starts_with(arg)) { guard_name = arg; m.guarded[fi] = true; }
                    break;
                }
            }
            first = false;
            if (d.name == "if" || d.name == "ifdef" || d.name == "ifndef") {
                const bool guard = !guard_name.empty() && d.name == "ifndef" && arg == guard_name && conditions.empty();
                is_guard.push_back(guard);
                conditions.push_back(guard ? std::string{} : std::string(d.name) + " " + arg);
            } else if (d.name == "elif" || d.name == "elifdef" || d.name == "elifndef") {
                if (!conditions.empty()) conditions.back() = "elif " + arg;
            } else if (d.name == "else") {
                if (!conditions.empty()) conditions.back() = "else of " + conditions.back();
            } else if (d.name == "endif") {
                if (!conditions.empty()) { conditions.pop_back(); is_guard.pop_back(); }
            } else if (d.name == "include" || d.name == "include_next") {
                if (arg.size() < 2) continue;
                const char open = arg.front();
                const char close = open == '<' ? '>' : open == '"' ? '"' : 0;
                if (!close) continue;   // macro include: cannot resolve statically
                const auto end = arg.find(close, 1);
                if (end == std::string::npos) continue;
                Include inc;
                inc.file = fi;
                inc.line = tok.line;
                inc.spelled = arg.substr(1, end - 1);
                inc.angled = open == '<';
                for (std::size_t c = 0; c < conditions.size(); ++c)
                    if (!conditions[c].empty()) inc.condition += (inc.condition.empty() ? "" : " && ") + conditions[c];
                const auto here = std::filesystem::path(f.path).parent_path();
                if (!inc.angled)
                    if (auto hit = lookup(detail::normalize(here / inc.spelled))) { inc.resolved = true; inc.target = *hit; }
                if (!inc.resolved)
                    for (const auto& dir : opt.include_dirs)
                        if (auto hit = lookup(detail::normalize(std::filesystem::path(dir) / inc.spelled))) {
                            inc.resolved = true; inc.via_include_dir = true; inc.target = *hit; break;
                        }
                if (!inc.resolved && !inc.angled) {
                    std::error_code ec;
                    if (std::filesystem::is_regular_file(set.root() / here / inc.spelled, ec)) inc.outside_root = true;
                    else {
                        const auto leaf = detail::normalize(std::filesystem::path(inc.spelled).filename());
                        for (const auto& text : opt.reference_texts)
                            if (!leaf.empty() && text.find(leaf) != std::string::npos) { inc.generated = true; break; }
                    }
                }
                if (!inc.resolved && inc.angled) inc.system = true;
                if (!inc.resolved && !inc.angled && !inc.outside_root && !inc.generated) m.has_unresolved[fi] = true;
                m.by_file[fi].push_back(static_cast<std::uint32_t>(m.includes.size()));
                m.includes.push_back(std::move(inc));
            }
        }
    }
    return m;
}

inline SectionResult run(const LexedSet& lexed, const Model& m) {
    SectionResult out;
    out.section = "includes";
    const auto& set = *lexed.sources;
    Counter unresolved, system, conditional, outside, generated;
    for (std::uint32_t fi = 0; fi < set.size(); ++fi) {
        std::map<std::uint32_t, std::uint32_t> seen;   // target -> first line, unconditional only
        for (auto ii : m.by_file[fi]) {
            const auto& inc = m.includes[ii];
            if (!inc.condition.empty()) conditional.add(1);
            if (inc.system) { system.add(1); continue; }
            if (inc.outside_root) { outside.add(1); continue; }
            if (inc.generated) {
                generated.add(1);
                out.findings.add({"includes", "include.generated", Severity::Info, Confidence::Likely, set[fi].path, inc.line,
                                  "\"" + inc.spelled + "\" is written by the build (named in a build script)", {}});
                continue;
            }
            if (!inc.resolved) {
                unresolved.add(1);
                // Optional SDK headers sit behind #if; a missing one there is expected.
                out.findings.add({"includes", "include.unresolved",
                                  inc.condition.empty() ? Severity::Error : Severity::Info,
                                  inc.condition.empty() ? Confidence::Likely : Confidence::Candidate,
                                  set[fi].path, inc.line, "Quoted include not found: \"" + inc.spelled + "\"",
                                  inc.condition.empty() ? std::string{} : "under " + inc.condition});
                continue;
            }
            if (inc.target == fi)
                out.findings.add({"includes", "include.self", Severity::Error, Confidence::Verified, set[fi].path, inc.line,
                                  "File includes itself", {}});
            if (inc.condition.empty()) {
                const auto [it, fresh] = seen.emplace(inc.target, inc.line);
                if (!fresh)
                    out.findings.add({"includes", "include.duplicate", Severity::Advisory, Confidence::Verified, set[fi].path,
                                      inc.line, "Includes " + set[inc.target].path + " again (first at line " +
                                      std::to_string(it->second) + ")", {}});
            }
        }
    }
    out.metric("includes", m.includes.size());
    out.metric("unresolved_quoted", unresolved.value);
    out.metric("system_or_sdk", system.value);
    out.metric("outside_scan_root", outside.value);
    out.metric("generated_by_build", generated.value);
    out.metric("conditional", conditional.value);
    out.status = RunStatus::Complete;
    return out;
}

} // namespace mtb::audit::includes
