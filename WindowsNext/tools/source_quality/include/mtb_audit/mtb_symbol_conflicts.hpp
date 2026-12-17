#pragma once
// Section 6: symbol conflicts.
//   symbol.odr_type        the same fully qualified class, struct or enum is
//                          defined differently in two files (One Definition
//                          Rule violation: undefined behaviour if both are
//                          linked into one program)
//   symbol.duplicate_type  the same definition copied into two files
//   symbol.macro_conflict  a macro defined with different values
//   symbol.enum_alias      two enumerators of one enum share a value
//   symbol.registry_key    the same string key registered twice with the
//                          same register...() function
// Types in anonymous namespaces and in test programs are separate per
// program and are not compared. Definitions are compared token by token, not
// by hash.
#include "mtb_audit_common.hpp"

#include <map>

namespace mtb::audit::symbols {

struct Options {
    // Files under these folders are separate programs (tests, tools) and are
    // not checked for cross-file type conflicts.
    std::vector<std::string> separate_program_dirs{"Tests/", "tools/", "benchmarks/"};
};

namespace detail {
struct Def { std::uint32_t file; std::uint32_t line; std::vector<std::string_view> body; bool conditional = false; };
inline std::size_t match_close(const SourceFile& f, const std::vector<Token>& t, std::size_t open) {
    int depth = 0;
    for (std::size_t i = open; i < t.size(); ++i) {
        const auto x = t[i].text(f);
        if (t[i].kind != TokenKind::Punct) continue;
        if (x == "{") ++depth;
        else if (x == "}" && --depth == 0) return i;
    }
    return t.size();
}
} // namespace detail

inline SectionResult run(const LexedSet& lexed, const Options& opt = {}, const CancelToken* cancel = nullptr) {
    SectionResult out;
    out.section = "symbols";
    const auto& set = *lexed.sources;
    std::map<std::string, std::vector<detail::Def>> types;
    struct Macro { std::uint32_t file, line; std::string value; };
    std::map<std::string, std::vector<Macro>> macros;
    std::map<std::string, std::vector<std::pair<std::uint32_t, std::uint32_t>>> registry;   // "fn|key" -> places
    Counter enum_aliases;
    auto separate = [&](const std::string& p) {
        for (const auto& d : opt.separate_program_dirs) if (p.starts_with(d) || p.find("/" + d) != std::string::npos) return true;
        return false;
    };
    for (std::uint32_t fi = 0; fi < set.size(); ++fi) {
        if (cancel && cancel->cancelled()) { out.status = RunStatus::Cancelled; return out; }
        const auto& f = set[fi];
        const auto& t = lexed.tokens[fi];
        const bool compare_types = !separate(f.path) && !is_third_party(f.path);
        std::string guard;
        bool first = true;
        std::vector<bool> open_conditions;   // true = include guard
        auto under_condition = [&] { return std::find(open_conditions.begin(), open_conditions.end(), false) != open_conditions.end(); };
        ScopeWalker walk(f, t);
        for (std::size_t i = 0; i < t.size(); ++i) {
            const auto& tok = t[i];
            const auto x = tok.text(f);
            if (tok.kind == TokenKind::Preprocessor) {
                const auto d = parse_directive(x);
                // An include guard is a leading #ifndef X followed by #define X;
                // a leading #ifndef _WIN32 is a real condition.
                bool is_guard = false;
                if (first && d.name == "ifndef" && i + 1 < t.size() && t[i + 1].kind == TokenKind::Preprocessor) {
                    const auto next = parse_directive(t[i + 1].text(f));
                    if (next.name == "define" && next.argument.substr(0, d.argument.size()) == d.argument) {
                        is_guard = true;
                        guard = std::string(d.argument);
                    }
                }
                if (d.name == "if" || d.name == "ifdef" || d.name == "ifndef") open_conditions.push_back(is_guard);
                else if (d.name == "endif" && !open_conditions.empty()) open_conditions.pop_back();
                first = false;
                if (d.name == "define") {
                    std::size_t n = 0;
                    while (n < d.argument.size() && mtb::audit::detail::ident_char(d.argument[n])) ++n;
                    std::string name(d.argument.substr(0, n));
                    if (name.empty() || name == guard || separate(f.path)) continue;   // test programs each define their own CHECK
                    std::string value;
                    for (char c : d.argument.substr(n)) if (c != ' ' && c != '\t' && c != '\\' && c != '\r' && c != '\n') value.push_back(c);
                    macros[name].push_back({fi, tok.line, value});
                }
                continue;
            }
            first = false;
            // Registry keys: register...( "key"
            if (tok.kind == TokenKind::Identifier && (x.starts_with("register") || x.starts_with("add_node")) && i + 2 < t.size() &&
                t[i + 1].text(f) == "(" && t[i + 2].kind == TokenKind::String && !separate(f.path))
                registry[std::string(x) + "|" + std::string(t[i + 2].text(f))].push_back({fi, tok.line});
            walk.step(i);
            if (tok.kind != TokenKind::Punct || x != "{" || walk.kind_of(i) != Scope::Type) continue;
            const auto& st = walk.stack();
            const auto& frame = st.back();
            if (frame.name.empty() || walk.in_anonymous_namespace() || walk.in_function()) continue;
            const auto close = detail::match_close(f, t, i);
            // Enumerators with explicit equal values.
            bool is_enum = false;
            for (std::size_t q = i; q > 0 && q + 6 > i;) { --q; if (t[q].text(f) == "enum") is_enum = true; }
            if (is_enum) {
                std::map<std::string, std::string> by_value;
                for (std::size_t q = i + 1; q + 2 < close; ++q) {
                    if (t[q].kind == TokenKind::Identifier && t[q + 1].text(f) == "=" &&
                        (t[q + 2].kind == TokenKind::Number) && (q + 3 >= close || t[q + 3].text(f) == "," || t[q + 3].text(f) == "}")) {
                        const auto v = std::string(t[q + 2].text(f));
                        const auto [it, fresh] = by_value.emplace(v, std::string(t[q].text(f)));
                        if (!fresh) {
                            enum_aliases.add(1);
                            out.findings.add({"symbols", "symbol.enum_alias", Severity::Advisory, Confidence::Verified, f.path, t[q].line,
                                              std::string(t[q].text(f)) + " and " + it->second + " have the same value " + v +
                                                  " in " + walk.qualified(), {}});
                        }
                    }
                }
            }
            if (!compare_types || close >= t.size()) continue;
            detail::Def def{fi, tok.line, {}, under_condition()};
            def.body.reserve(close - i);
            for (std::size_t q = i; q <= close; ++q) def.body.push_back(t[q].text(f));
            types[walk.qualified()].push_back(std::move(def));
        }
    }
    Counter odr, dup, macro_conflicts, registry_dups;
    for (auto& [name, defs] : types) {
        if (defs.size() < 2) continue;
        // Group identical bodies; more than one group is a conflict.
        std::vector<std::vector<std::size_t>> groups;
        for (std::size_t d = 0; d < defs.size(); ++d) {
            bool placed = false;
            for (auto& g : groups) if (defs[g.front()].body == defs[d].body) { g.push_back(d); placed = true; break; }
            if (!placed) groups.push_back({d});
        }
        // Same file twice (e.g. #if / #else variants) is not a cross-file conflict.
        bool cross_file = false;
        for (std::size_t d = 1; d < defs.size(); ++d) if (defs[d].file != defs[0].file) cross_file = true;
        if (!cross_file) continue;
        std::string where;
        for (const auto& d : defs) if (where.size() < 300) where += (where.empty() ? "" : ", ") + set[d.file].path + ":" + std::to_string(d.line);
        if (groups.size() > 1) {
            // A definition behind #if is usually a platform or configuration
            // alternative (Windows type and a non-Windows stub): Advisory.
            // Otherwise it is a real hazard. The scanner cannot see which
            // targets link which files, so a clash is a Warning: any program
            // that includes or links both definitions is ill-formed.
            const bool alternative = std::any_of(defs.begin(), defs.end(), [](const detail::Def& d) { return d.conditional; });
            if (!alternative) odr.add(1);
            out.findings.add({"symbols", alternative ? "symbol.conditional_alternative" : "symbol.odr_type",
                              alternative ? Severity::Advisory : Severity::Warning,
                              alternative ? Confidence::Candidate : Confidence::Verified, set[defs[0].file].path, defs[0].line,
                              name + " has " + std::to_string(groups.size()) + " different definitions" +
                                  (alternative ? " (at least one behind #if: likely a platform alternative)"
                                               : "; a program that includes or links both is ill-formed"),
                              where});
        } else {
            dup.add(1);
            out.findings.add({"symbols", "symbol.duplicate_type", Severity::Warning, Confidence::Verified, set[defs[1].file].path,
                              defs[1].line, name + " is defined identically in " + std::to_string(defs.size()) + " files", where});
        }
    }
    for (auto& [name, defs] : macros) {
        std::vector<std::string> values;
        for (const auto& d : defs) if (std::find(values.begin(), values.end(), d.value) == values.end()) values.push_back(d.value);
        if (values.size() < 2) continue;
        bool cross_file = false;
        for (const auto& d : defs) if (d.file != defs[0].file) cross_file = true;
        if (!cross_file) continue;   // #if/#else alternatives in one file
        macro_conflicts.add(1);
        std::string where;
        for (const auto& d : defs) if (where.size() < 300) where += (where.empty() ? "" : ", ") + set[d.file].path + ":" + std::to_string(d.line) + "=" + d.value;
        out.findings.add({"symbols", "symbol.macro_conflict", Severity::Warning, Confidence::Verified, set[defs[0].file].path,
                          defs[0].line, "Macro " + name + " is defined with " + std::to_string(values.size()) + " different values", where});
    }
    for (auto& [key, places] : registry) {
        if (places.size() < 2) continue;
        registry_dups.add(1);
        const auto bar = key.find('|');
        out.findings.add({"symbols", "symbol.registry_key", Severity::Warning, Confidence::Candidate, set[places[1].first].path,
                          places[1].second, key.substr(0, bar) + " is called twice with " + key.substr(bar + 1),
                          set[places[0].first].path + ":" + std::to_string(places[0].second)});
    }
    out.metric("types_compared", types.size());
    out.metric("odr_conflicts", odr.value);
    out.metric("duplicate_types", dup.value);
    out.metric("macro_conflicts", macro_conflicts.value);
    out.metric("enum_aliases", enum_aliases.value);
    out.metric("registry_duplicates", registry_dups.value);
    out.status = RunStatus::Complete;
    return out;
}

} // namespace mtb::audit::symbols
