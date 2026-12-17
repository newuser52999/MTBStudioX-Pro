#pragma once
// Section 2: source auditor. Per-file rules, each tied to a defect class this
// codebase has actually had (see INTEGRATION_20261218.md):
//   source.stray_backslash      '\' outside a literal, e.g. a literal "\n" pasted into code
//   source.include_escape       an #include whose argument contains "\n" or "\t" text
//   source.unterminated         string, char or comment runs to the end of the file
//   source.windows_macro_name   small, near, far, interface, hyper used as names
//   source.minmax_macro         std::min( / std::max( in a file that includes <windows.h> without NOMINMAX
//   source.using_namespace      using namespace at file scope in a header
//   source.missing_guard        header without #pragma once or an include guard
//   source.large_stack_array    local array over 16 KiB (worker threads have small stacks)
//   source.unsafe_c_function    strcpy, strcat, sprintf, vsprintf, gets
//   source.invalid_utf8         bytes that are not UTF-8 (MSVC /utf-8 rejects them)
//   source.todo                 TODO / FIXME notes (counted, informational)
#include "mtb_audit_common.hpp"

namespace mtb::audit::source_auditor {

struct Options {
    std::uint64_t stack_array_limit = 16 * 1024;
};

namespace detail {
inline bool valid_utf8(std::string_view s, std::size_t& bad_at) {
    std::size_t i = 0;
    while (i < s.size()) {
        const auto c = static_cast<unsigned char>(s[i]);
        std::size_t n = c < 0x80 ? 1 : (c >> 5) == 0x6 ? 2 : (c >> 4) == 0xE ? 3 : (c >> 3) == 0x1E ? 4 : 0;
        if (n == 0 || i + n > s.size()) { bad_at = i; return false; }
        for (std::size_t k = 1; k < n; ++k)
            if ((static_cast<unsigned char>(s[i + k]) & 0xC0) != 0x80) { bad_at = i; return false; }
        i += n;
    }
    return true;
}
inline std::uint64_t element_size(std::string_view type) {
    if (type == "char" || type == "byte" || type == "uint8_t" || type == "int8_t" || type == "bool" || type == "char8_t") return 1;
    if (type == "wchar_t" || type == "char16_t" || type == "uint16_t" || type == "int16_t" || type == "short") return 2;
    if (type == "int" || type == "float" || type == "uint32_t" || type == "int32_t" || type == "char32_t" || type == "unsigned") return 4;
    if (type == "double" || type == "uint64_t" || type == "int64_t" || type == "size_t" || type == "long") return 8;
    return 0;
}
inline std::optional<std::uint64_t> integer(std::string_view n) {
    std::uint64_t v = 0;
    std::string digits;
    for (char c : n) if (c != '\'') digits.push_back(c);
    while (!digits.empty() && (digits.back() == 'u' || digits.back() == 'U' || digits.back() == 'l' || digits.back() == 'L'))
        digits.pop_back();
    if (digits.empty()) return std::nullopt;
    int base = 10;
    std::size_t i = 0;
    if (digits.size() > 2 && digits[0] == '0' && (digits[1] == 'x' || digits[1] == 'X')) { base = 16; i = 2; }
    for (; i < digits.size(); ++i) {
        const char c = digits[i];
        int d = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
        if (d < 0 || d >= base) return std::nullopt;
        if (!checked_mul(v, static_cast<std::uint64_t>(base), v) || !checked_add(v, static_cast<std::uint64_t>(d), v)) return std::nullopt;
    }
    return v;
}
} // namespace detail

inline SectionResult run(const LexedSet& lexed, const Options& opt = {}, const CancelToken* cancel = nullptr) {
    SectionResult out;
    out.section = "source";
    const auto& set = *lexed.sources;
    Counter todo, stray, third_party;
    auto add = [&](const SourceFile& f, std::string rule, Severity s, Confidence c, std::uint32_t line, std::string msg, std::string ev = {}) {
        out.findings.add({"source", std::move(rule), s, c, f.path, line, std::move(msg), std::move(ev)});
    };
    for (std::size_t fi = 0; fi < set.size(); ++fi) {
        if (cancel && cancel->cancelled()) { out.status = RunStatus::Cancelled; return out; }
        const auto& f = set[fi];
        const auto& t = lexed.tokens[fi];
        const auto& st = lexed.stats[fi];
        if (f.path.ends_with(".hlsl")) continue;   // shaders: only scanned for references
        if (is_third_party(f.path)) { third_party.add(1); continue; }   // maintained upstream
        for (auto line : st.stray_backslash_lines) {
            stray.add(1);
            add(f, "source.stray_backslash", Severity::Error, Confidence::Likely, line,
                "Backslash outside a string: a literal \\n or \\t pasted into code breaks or hides the next line");
        }
        if (st.unterminated)
            add(f, "source.unterminated", Severity::Error, Confidence::Likely, f.line_of(f.text.size()),
                "A string, character literal or comment is not closed before the end of the file");
        std::size_t bad = 0;
        if (!detail::valid_utf8(f.text, bad))
            add(f, "source.invalid_utf8", Severity::Warning, Confidence::Verified, f.line_of(bad),
                "Not valid UTF-8; MSVC with /utf-8 rejects or misreads it");

        bool has_guard = false, includes_windows = false, nominmax = false;
        bool first_directive = true;
        for (const auto& tok : t) {
            if (tok.kind != TokenKind::Preprocessor) continue;
            const auto d = parse_directive(tok.text(f));
            if (d.name == "pragma" && d.argument.starts_with("once")) has_guard = true;
            if (first_directive && d.name == "ifndef") has_guard = true;
            first_directive = false;
            if (d.name == "include" && (d.argument.find("\\n") != std::string_view::npos || d.argument.find("\\t") != std::string_view::npos))
                add(f, "source.include_escape", Severity::Error, Confidence::Verified, tok.line,
                    "#include line contains the text \\n or \\t", std::string(d.argument.substr(0, 80)));
            if (d.name == "include" && (d.argument == "<windows.h>" || d.argument == "<Windows.h>")) includes_windows = true;
            if (d.name == "define" && d.argument.starts_with("NOMINMAX")) nominmax = true;
        }
        // A header whose comment says it has no guard on purpose (a force-
        // included prologue such as Tests/keep_asserts.hpp) is left alone.
        const bool guard_waived = f.text.find("No include guard") != std::string::npos || f.text.find("no include guard") != std::string::npos;
        if (f.is_header() && !has_guard && !guard_waived)
            add(f, "source.missing_guard", Severity::Warning, Confidence::Verified, 1, "Header has no #pragma once or include guard");

        const auto scopes = brace_scopes(f, t);
        std::vector<Scope> stack;
        auto in_function = [&] { return std::find(stack.begin(), stack.end(), Scope::Function) != stack.end(); };
        auto at_file_scope = [&] { return std::all_of(stack.begin(), stack.end(), [](Scope s) { return s == Scope::Namespace; }); };
        for (std::size_t i = 0; i < t.size(); ++i) {
            const auto& tok = t[i];
            const auto x = tok.text(f);
            if (tok.kind == TokenKind::Punct) {
                if (x == "{") stack.push_back(scopes[i]);
                else if (x == "}" && !stack.empty()) stack.pop_back();
                continue;
            }
            if (tok.kind != TokenKind::Identifier) continue;
            const auto prev = i > 0 ? t[i - 1].text(f) : std::string_view{};
            const auto next = i + 1 < t.size() ? t[i + 1].text(f) : std::string_view{};
            // Only code that can meet the Windows headers: engine sources (the
            // Windows app includes them after <windows.h>) or a file that
            // includes <windows.h> itself. Standalone tests and tools are not.
            if ((f.path.starts_with("Source/") || includes_windows) &&
                (x == "small" || x == "near" || x == "far" || x == "interface" || x == "hyper") && prev != "::" &&
                !(i > 0 && t[i - 1].kind == TokenKind::Punct && prev == "#"))
                add(f, "source.windows_macro_name", Severity::Warning, Confidence::Likely, tok.line,
                    "'" + std::string(x) + "' is a macro in the Windows headers; this name breaks when they are included");
            if (includes_windows && !nominmax && (x == "min" || x == "max") && prev == "::" && i >= 2 &&
                t[i - 2].text(f) == "std" && next == "(" && !(i >= 3 && t[i - 3].text(f) == "("))
                add(f, "source.minmax_macro", Severity::Warning, Confidence::Likely, tok.line,
                    "std::" + std::string(x) + "( after <windows.h> without NOMINMAX; write (std::" + std::string(x) + ")(");
            if (x == "using" && next == "namespace" && f.is_header() && at_file_scope())
                add(f, "source.using_namespace", Severity::Warning, Confidence::Verified, tok.line,
                    "using namespace at file scope in a header affects every file that includes it");
            if ((x == "strcpy" || x == "strcat" || x == "sprintf" || x == "vsprintf" || x == "gets") && next == "(" &&
                prev != "." && prev != "->")
                add(f, "source.unsafe_c_function", Severity::Warning, Confidence::Likely, tok.line,
                    std::string(x) + " has no length limit; use snprintf or std::string");
            // std::array<T, N> name inside a function, not static.
            if (in_function() && x == "array" && prev == "::" && i + 6 < t.size() && t[i + 1].text(f) == "<" &&
                t[i + 3].text(f) == "," && t[i + 4].kind == TokenKind::Number && t[i + 5].text(f) == ">" &&
                t[i + 6].kind == TokenKind::Identifier) {
                bool is_static = false;
                for (std::size_t back = i; back > 0 && back + 6 > i; --back) {
                    const auto y = t[back - 1].text(f);
                    if (y == "static" || y == "thread_local") is_static = true;
                    if (y == ";" || y == "{" || y == "}") break;
                }
                const auto size = detail::element_size(t[i + 2].text(f));
                const auto count = detail::integer(t[i + 4].text(f));
                std::uint64_t bytes = 0;
                if (size && count && checked_mul(size, *count, bytes) && bytes > opt.stack_array_limit && !is_static)
                    add(f, "source.large_stack_array", Severity::Warning, Confidence::Likely, tok.line,
                        std::to_string(bytes / 1024) + " KiB std::array on the stack; use std::vector or a static buffer",
                        "std::array<" + std::string(t[i + 2].text(f)) + "," + std::string(t[i + 4].text(f)) + "> " +
                        std::string(t[i + 6].text(f)));
            }
            // T name[N] inside a function, not static.
            if (in_function() && i + 4 < t.size() && t[i + 2].text(f) == "[" && t[i + 1].kind == TokenKind::Identifier &&
                t[i + 3].kind == TokenKind::Number && t[i + 4].text(f) == "]") {
                const auto size = detail::element_size(x);
                const auto count = detail::integer(t[i + 3].text(f));
                bool is_static = false;
                for (std::size_t back = i; back > 0 && back + 4 > i; --back) {
                    const auto y = t[back - 1].text(f);
                    if (y == "static" || y == "thread_local") is_static = true;
                    if (y == ";" || y == "{" || y == "}") break;
                }
                std::uint64_t bytes = 0;
                if (size && count && checked_mul(size, *count, bytes) && bytes > opt.stack_array_limit && !is_static)
                    add(f, "source.large_stack_array", Severity::Warning, Confidence::Likely, tok.line,
                        std::to_string(bytes / 1024) + " KiB array on the stack; use std::vector or a static buffer",
                        std::string(x) + " " + std::string(t[i + 1].text(f)) + "[" + std::string(t[i + 3].text(f)) + "]");
            }
        }
        // TODO notes in comments: counted per file.
        std::uint32_t notes = 0;
        for (std::size_t p = f.text.find("TODO"); p != std::string::npos; p = f.text.find("TODO", p + 4)) ++notes;
        for (std::size_t p = f.text.find("FIXME"); p != std::string::npos; p = f.text.find("FIXME", p + 5)) ++notes;
        if (notes) {
            todo.add(notes);
            add(f, "source.todo", Severity::Info, Confidence::Candidate, 1, std::to_string(notes) + " TODO/FIXME notes");
        }
    }
    out.metric("files", set.size());
    out.metric("stray_backslashes", stray.value);
    out.metric("third_party_files_skipped", third_party.value);
    out.metric("todo_notes", todo.value);
    out.status = RunStatus::Complete;
    return out;
}

} // namespace mtb::audit::source_auditor
