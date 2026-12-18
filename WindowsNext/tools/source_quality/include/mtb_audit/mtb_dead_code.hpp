#pragma once
// Section 5: dead code. ADVISORY ONLY.
//
// Without a whole-program, compiler-backed view no tool can prove C++ code is
// unused, so every result here is a Candidate for a person to review. Nothing
// is ever deleted.
//   dead.unreferenced_file   a header no file includes and no build or
//                            workflow file names
//   dead.unused_function     a function defined in the scanned code whose name
//                            appears nowhere else: not in code, strings,
//                            CMake, workflows or shaders
// Protected, never reported: entry points, constructors and destructors,
// virtual/override members, operators, exported or C-linkage functions,
// callbacks and handlers by naming convention, Qt slots, and any name that
// also appears inside a string literal (registries, reflection, Blueprint
// node tables).
#include "mtb_include_analyzer.hpp"

#include <unordered_map>

namespace mtb::audit::dead_code {

struct Options {
    // Extra text searched for names and file names: CMakeLists.txt, workflow
    // files, scripts. Owned by the caller.
    std::vector<std::string> reference_texts;
    bool report_files = true;
    bool report_functions = true;
};

namespace detail {
inline bool protected_name(std::string_view n) {
    static constexpr std::string_view exact[] = {"main", "wmain", "WinMain", "wWinMain", "DllMain", "operator",
                                                 "begin", "end", "size", "swap", "hash", "get", "data"};
    for (auto e : exact) if (n == e) return true;
    return n.starts_with("on_") || n.starts_with("On") || n.ends_with("Proc") || n.ends_with("_proc") ||
           n.ends_with("Callback") || n.ends_with("_callback") || n.starts_with("test_") || n.starts_with("Test") ||
           n.starts_with("__");
}
} // namespace detail

inline SectionResult run(const LexedSet& lexed, const includes::Model& m, const Options& opt = {},
                         const CancelToken* cancel = nullptr) {
    SectionResult out;
    out.section = "dead_code";
    const auto& set = *lexed.sources;
    // How often each identifier occurs anywhere, and every word inside strings.
    std::unordered_map<std::string_view, std::uint32_t> uses;
    std::unordered_map<std::string, std::uint32_t> in_strings;
    auto add_words = [&](std::string_view text) {
        std::size_t i = 0;
        while (i < text.size()) {
            while (i < text.size() && !mtb::audit::detail::ident_start(text[i])) ++i;
            std::size_t k = i;
            while (k < text.size() && mtb::audit::detail::ident_char(text[k])) ++k;
            if (k > i) ++in_strings[std::string(text.substr(i, k - i))];
            i = k;
        }
    };
    for (std::size_t fi = 0; fi < set.size(); ++fi) {
        for (const auto& tok : lexed.tokens[fi]) {
            const auto x = tok.text(set[fi]);
            if (tok.kind == TokenKind::Identifier) ++uses[x];
            else if (tok.kind == TokenKind::String || tok.kind == TokenKind::Preprocessor) add_words(x);
        }
    }
    for (const auto& text : opt.reference_texts) add_words(text);

    Counter files_reported, functions_reported;
    if (opt.report_files) {
        std::vector<bool> included(set.size(), false);
        for (const auto& inc : m.includes) if (inc.resolved) included[inc.target] = true;
        for (std::uint32_t fi = 0; fi < set.size(); ++fi) {
            const auto& f = set[fi];
            if (!f.is_header() || included[fi] || is_third_party(f.path)) continue;
            const auto stem = generic_utf8(std::filesystem::path(f.path).filename());
            bool named = false;
            for (const auto& text : opt.reference_texts) if (text.find(stem) != std::string::npos) { named = true; break; }
            if (named) continue;
            files_reported.add(1);
            out.findings.add({"dead_code", "dead.unreferenced_file", Severity::Advisory, Confidence::Candidate, f.path, 1,
                              "No file includes this header and no build file names it", {}});
        }
    }
    if (opt.report_functions) {
        for (std::uint32_t fi = 0; fi < set.size(); ++fi) {
            if (cancel && cancel->cancelled()) { out.status = RunStatus::Cancelled; return out; }
            const auto& f = set[fi];
            if (is_third_party(f.path)) continue;
            const auto& t = lexed.tokens[fi];
            ScopeWalker walk(f, t);
            for (std::size_t i = 0; i < t.size(); ++i) {
                walk.step(i);
                if (t[i].kind != TokenKind::Punct || t[i].text(f) != "{" || walk.kind_of(i) != Scope::Function) continue;
                // Only bodies opened directly in a namespace or type.
                const auto& st = walk.stack();
                if (st.size() >= 2 && st[st.size() - 2].kind == Scope::Function) continue;
                // Find the matching ')' before the '{', then the name before its '('.
                std::size_t k = i;
                while (k > 0 && t[k - 1].text(f) != ")") {
                    --k;
                    const auto x = t[k].text(f);
                    if (x == ";" || x == "}" || x == "{" || x == "=") { k = 0; break; }
                }
                if (k == 0) continue;
                std::size_t close = k - 1;
                int depth = 0;
                std::size_t open = close;
                for (std::size_t q = close + 1; q-- > 0;) {
                    const auto x = t[q].text(f);
                    if (x == ")") ++depth;
                    else if (x == "(" && --depth == 0) { open = q; break; }
                    if (q == 0) break;
                }
                if (open == close || open == 0) continue;
                std::size_t name_at = open - 1;
                if (t[name_at].kind != TokenKind::Identifier) continue;
                const auto name = t[name_at].text(f);
                static constexpr std::string_view statements[] = {"if", "for", "while", "switch", "catch", "return", "sizeof",
                                                                  "decltype", "noexcept", "alignof", "static_assert", "requires"};
                bool statement = false;
                for (auto s : statements) if (name == s) statement = true;
                if (statement || detail::protected_name(name)) continue;
                // Head of the declaration: look for protecting keywords.
                bool protect = false;
                for (std::size_t q = name_at; q > 0;) {
                    --q;
                    const auto x = t[q].text(f);
                    if (x == ";" || x == "}" || x == "{" || x == ":" || x == "public" || x == "private" || x == "protected") break;
                    if (x == "virtual" || x == "operator" || x == "~" || x == "extern" || x == "__declspec" || x == "Q_INVOKABLE" ||
                        x == "Q_SLOT" || x == "slots" || x == "friend" || x.starts_with("MTB_")) protect = true;
                }
                for (std::size_t q = close + 1; q < i; ++q) {
                    const auto x = t[q].text(f);
                    if (x == "override" || x == "final" || x == ":") protect = true;
                }
                if (!st.empty() && st.back().kind == Scope::Type && st.back().name == name) protect = true;   // constructor
                if (protect) continue;
                const auto u = uses.find(name);
                if (u == uses.end() || u->second > 1) continue;
                if (in_strings.count(std::string(name))) continue;
                functions_reported.add(1);
                out.findings.add({"dead_code", "dead.unused_function", Severity::Advisory, Confidence::Candidate, f.path,
                                  t[name_at].line, "'" + std::string(name) + "' is defined but its name appears nowhere else",
                                  walk.qualified()});
            }
        }
    }
    out.metric("unreferenced_files", files_reported.value);
    out.metric("unused_functions", functions_reported.value);
    out.status = RunStatus::Complete;
    out.status_reason = "advisory: no compiler-backed whole-program evidence";
    return out;
}

} // namespace mtb::audit::dead_code
