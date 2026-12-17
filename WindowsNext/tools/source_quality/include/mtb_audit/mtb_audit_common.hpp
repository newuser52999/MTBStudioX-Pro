#pragma once
// MTBStudioX Pro Source Quality System — shared foundation.
// Claude's verified version (2026-12-18), written from the specification in
// issue #14. Development tool only: nothing here is linked into the app,
// the editor or exported games (see SourceQuality.cmake).
//
// Every section uses these types: one lexer, one file store, one hash (the
// engine's own mtb_fnv1a.hpp), one findings list with a hard size limit,
// checked arithmetic and cooperative cancellation.
#include "../../../../Source/Core/mtb_fnv1a.hpp"

#include <algorithm>
#include <cctype>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <limits>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace mtb::audit {

inline constexpr std::string_view tool_name = "MTBStudioX Source Quality System";
inline constexpr std::string_view tool_version = "1.0.0-claude-verified";

// ---------------------------------------------------------------- arithmetic
// Counters that saturate instead of wrapping; `overflowed` records that it
// happened so a report never shows a wrapped total as real.
struct Counter {
    std::uint64_t value = 0;
    bool overflowed = false;
    void add(std::uint64_t amount) noexcept {
        if (amount > std::numeric_limits<std::uint64_t>::max() - value) {
            value = std::numeric_limits<std::uint64_t>::max();
            overflowed = true;
        } else {
            value += amount;
        }
    }
};

[[nodiscard]] inline bool checked_add(std::uint64_t a, std::uint64_t b, std::uint64_t& out) noexcept {
    if (b > std::numeric_limits<std::uint64_t>::max() - a) return false;
    out = a + b;
    return true;
}
[[nodiscard]] inline bool checked_mul(std::uint64_t a, std::uint64_t b, std::uint64_t& out) noexcept {
    if (a != 0 && b > std::numeric_limits<std::uint64_t>::max() / a) return false;
    out = a * b;
    return true;
}
// size_t to uint32 index, refusing values that do not fit.
[[nodiscard]] inline bool to_index(std::size_t value, std::uint32_t& out) noexcept {
    if (value > std::numeric_limits<std::uint32_t>::max()) return false;
    out = static_cast<std::uint32_t>(value);
    return true;
}

// -------------------------------------------------------------- cancellation
class CancelToken {
public:
    void cancel() noexcept { flag_.store(true, std::memory_order_relaxed); }
    [[nodiscard]] bool cancelled() const noexcept { return flag_.load(std::memory_order_relaxed); }
private:
    std::atomic<bool> flag_{false};
};

// ------------------------------------------------------------------ findings
enum class Severity : std::uint8_t { Info, Advisory, Warning, Error };
// How sure the finding is. Candidate: a pattern match a person must review.
// Likely: strong evidence. Verified: confirmed by an exact check (for example
// byte-for-byte equal files or token-for-token equal code).
enum class Confidence : std::uint8_t { Candidate, Likely, Verified };

[[nodiscard]] constexpr std::string_view to_string(Severity s) noexcept {
    switch (s) {
    case Severity::Info: return "info";
    case Severity::Advisory: return "advisory";
    case Severity::Warning: return "warning";
    case Severity::Error: return "error";
    }
    return "unknown";
}
[[nodiscard]] constexpr std::string_view to_string(Confidence c) noexcept {
    switch (c) {
    case Confidence::Candidate: return "candidate";
    case Confidence::Likely: return "likely";
    case Confidence::Verified: return "verified";
    }
    return "unknown";
}

struct Finding {
    std::string section;   // "duplicates", "includes", ...
    std::string rule;      // stable id, e.g. "include.unresolved"
    Severity severity = Severity::Info;
    Confidence confidence = Confidence::Candidate;
    std::string file;      // generic UTF-8 path relative to the scan root
    std::uint32_t line = 0;
    std::string message;
    std::string evidence;  // short supporting detail, never whole files
};

// Holds at most `limit` findings. Further ones are counted, not stored, and
// the report says it was truncated.
class Findings {
public:
    explicit Findings(std::size_t limit = 20000) : limit_(limit) {}
    bool add(Finding f) {
        total_.add(1);
        if (items_.size() >= limit_) { truncated_ = true; return false; }
        items_.push_back(std::move(f));
        return true;
    }
    void merge(const Findings& other) {
        for (const auto& f : other.items_) add(f);
        const auto dropped = other.total_.value - other.items_.size();
        total_.add(dropped);
        if (dropped != 0 || other.truncated_) truncated_ = true;
        if (other.total_.overflowed) total_.overflowed = true;
    }
    [[nodiscard]] const std::vector<Finding>& items() const noexcept { return items_; }
    [[nodiscard]] std::uint64_t total() const noexcept { return total_.value; }
    [[nodiscard]] bool truncated() const noexcept { return truncated_; }
    [[nodiscard]] std::size_t limit() const noexcept { return limit_; }
    void sort() {
        std::stable_sort(items_.begin(), items_.end(), [](const Finding& a, const Finding& b) {
            if (a.severity != b.severity) return a.severity > b.severity;
            if (a.file != b.file) return a.file < b.file;
            if (a.line != b.line) return a.line < b.line;
            return a.rule < b.rule;
        });
    }
private:
    std::vector<Finding> items_;
    Counter total_;
    std::size_t limit_;
    bool truncated_ = false;
};

// ---------------------------------------------------------------- file store
// Owns the text of every scanned file for the whole run, so string_views and
// token offsets into it stay valid.
struct SourceFile {
    std::string path;                 // relative, generic, UTF-8
    std::filesystem::path full;
    std::string text;
    std::vector<std::uint32_t> line_starts;
    [[nodiscard]] std::uint32_t line_of(std::size_t offset) const noexcept {
        const auto it = std::upper_bound(line_starts.begin(), line_starts.end(),
                                         static_cast<std::uint32_t>(std::min<std::size_t>(offset, text.size())));
        return static_cast<std::uint32_t>(it - line_starts.begin());
    }
    [[nodiscard]] bool is_header() const noexcept {
        return path.ends_with(".hpp") || path.ends_with(".h") || path.ends_with(".hh") || path.ends_with(".inl");
    }
};

inline std::string generic_utf8(const std::filesystem::path& p) {
    const auto u8 = p.generic_u8string();
    return std::string(reinterpret_cast<const char*>(u8.data()), u8.size());
}

// Vendored code (dr_flac, stb, ...) is scanned so includes resolve, but style,
// duplicate, dead-code and symbol findings are not raised against it: it is
// maintained upstream and must not be edited here.
inline bool is_third_party(std::string_view path) {
    std::size_t start = 0;
    while (start <= path.size()) {
        auto end = path.find('/', start);
        if (end == std::string_view::npos) end = path.size();
        std::string part;
        for (char c : path.substr(start, end - start)) part.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
        if (part == "thirdparty" || part == "third_party" || part == "vendor" || part == "external") return end != path.size();
        start = end + 1;
    }
    return false;
}

struct ScanOptions {
    std::vector<std::string> extensions{".hpp", ".h", ".hh", ".inl", ".cpp", ".cc", ".cxx", ".hlsl"};
    // Folder names never scanned: build output, third-party and VCS data.
    std::vector<std::string> skip_dirs{".git", "build", "out", "third_party", "external", "node_modules"};
    std::uint64_t max_file_bytes = 8ULL * 1024 * 1024;
    std::size_t max_files = 50000;
};

struct LoadError { std::string path; std::string reason; };

class SourceSet {
public:
    // Reads every matching file under `root`, sorted by path so all output is
    // deterministic. Unreadable or oversized files are listed, not skipped
    // silently.
    bool load(const std::filesystem::path& root, const ScanOptions& options, const CancelToken* cancel = nullptr) {
        root_ = root;
        std::error_code ec;
        std::vector<std::filesystem::path> found;
        std::filesystem::recursive_directory_iterator it(root, std::filesystem::directory_options::skip_permission_denied, ec), end;
        if (ec) { errors_.push_back({generic_utf8(root), ec.message()}); return false; }
        for (; it != end; it.increment(ec)) {
            if (ec) { errors_.push_back({generic_utf8(it->path()), ec.message()}); ec.clear(); continue; }
            if (cancel && cancel->cancelled()) return false;
            const auto name = generic_utf8(it->path().filename());
            if (it->is_directory(ec)) {
                if (std::find(options.skip_dirs.begin(), options.skip_dirs.end(), name) != options.skip_dirs.end() ||
                    name.starts_with("build-") || name.starts_with("cmake-build"))
                    it.disable_recursion_pending();
                continue;
            }
            if (!it->is_regular_file(ec)) continue;
            const auto ext = generic_utf8(it->path().extension());
            if (std::find(options.extensions.begin(), options.extensions.end(), ext) == options.extensions.end()) continue;
            if (found.size() >= options.max_files) { truncated_ = true; break; }
            found.push_back(it->path());
        }
        std::sort(found.begin(), found.end());
        for (const auto& p : found) {
            if (cancel && cancel->cancelled()) return false;
            add_file(p, generic_utf8(std::filesystem::relative(p, root, ec)), options.max_file_bytes);
        }
        return true;
    }
    // For tests: adds text without touching the disk.
    void add_text(std::string relative, std::string text) {
        auto f = std::make_unique<SourceFile>();
        f->path = std::move(relative);
        f->full = root_ / f->path;
        f->text = std::move(text);
        index_lines(*f);
        files_.push_back(std::move(f));
    }
    [[nodiscard]] std::size_t size() const noexcept { return files_.size(); }
    [[nodiscard]] const SourceFile& operator[](std::size_t i) const noexcept { return *files_[i]; }
    [[nodiscard]] const std::vector<LoadError>& errors() const noexcept { return errors_; }
    [[nodiscard]] bool truncated() const noexcept { return truncated_; }
    [[nodiscard]] const std::filesystem::path& root() const noexcept { return root_; }
    [[nodiscard]] std::optional<std::size_t> find(std::string_view relative) const {
        for (std::size_t i = 0; i < files_.size(); ++i) if (files_[i]->path == relative) return i;
        return std::nullopt;
    }
    [[nodiscard]] std::uint64_t total_bytes() const noexcept {
        Counter c;
        for (const auto& f : files_) c.add(f->text.size());
        return c.value;
    }
private:
    static void index_lines(SourceFile& f) {
        f.line_starts.clear();
        f.line_starts.push_back(0);
        for (std::size_t i = 0; i < f.text.size(); ++i)
            if (f.text[i] == '\n') f.line_starts.push_back(static_cast<std::uint32_t>(i + 1));
    }
    void add_file(const std::filesystem::path& p, std::string rel, std::uint64_t max_bytes) {
        std::error_code ec;
        const auto size = std::filesystem::file_size(p, ec);
        if (ec) { errors_.push_back({rel, ec.message()}); return; }
        if (size > max_bytes || size > std::numeric_limits<std::uint32_t>::max()) {
            errors_.push_back({rel, "larger than the scan limit"});
            return;
        }
        std::ifstream in(p, std::ios::binary);
        if (!in) { errors_.push_back({rel, "cannot open"}); return; }
        auto f = std::make_unique<SourceFile>();
        f->text.resize(static_cast<std::size_t>(size));
        if (size != 0 && !in.read(f->text.data(), static_cast<std::streamsize>(size))) {
            errors_.push_back({rel, "short read (file changed while scanning?)"});
            return;
        }
        f->path = std::move(rel);
        f->full = p;
        index_lines(*f);
        files_.push_back(std::move(f));
    }
    std::filesystem::path root_;
    std::vector<std::unique_ptr<SourceFile>> files_;
    std::vector<LoadError> errors_;
    bool truncated_ = false;
};

// --------------------------------------------------------------------- lexer
enum class TokenKind : std::uint8_t { Identifier, Number, String, Char, Punct, Preprocessor };

struct Token {
    TokenKind kind;
    std::uint32_t offset;   // into SourceFile::text
    std::uint32_t length;
    std::uint32_t line;     // 1-based
    [[nodiscard]] std::string_view text(const SourceFile& f) const noexcept {
        return std::string_view(f.text).substr(offset, length);
    }
};

struct LexStats {
    std::uint32_t comment_lines = 0;
    std::uint32_t stray_backslashes = 0;   // '\' outside literals and not ending a line
    std::vector<std::uint32_t> stray_backslash_lines;
    bool unterminated = false;             // string, char or comment runs to end of file
};

namespace detail {
inline bool ident_start(char c) noexcept {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_' || static_cast<unsigned char>(c) >= 0x80;
}
inline bool ident_char(char c) noexcept { return ident_start(c) || (c >= '0' && c <= '9'); }
inline bool digit(char c) noexcept { return c >= '0' && c <= '9'; }
} // namespace detail

// C++ lexer good enough for auditing: comments, line continuations, string,
// character and raw string literals (with any encoding prefix), digit
// separators, and whole preprocessor directives as one token each.
inline std::vector<Token> lex(const SourceFile& f, LexStats* stats = nullptr) {
    using namespace detail;
    const std::string_view s(f.text);
    std::vector<Token> out;
    out.reserve(s.size() / 5 + 16);
    std::size_t i = 0;
    std::uint32_t line = 1;
    bool line_start = true;   // only whitespace so far on this logical line
    LexStats local;
    LexStats& st = stats ? *stats : local;
    auto push = [&](TokenKind k, std::size_t b, std::size_t e, std::uint32_t ln) {
        out.push_back(Token{k, static_cast<std::uint32_t>(b), static_cast<std::uint32_t>(e - b), ln});
    };
    auto count_newlines = [&](std::size_t b, std::size_t e) {
        for (std::size_t k = b; k < e; ++k) if (s[k] == '\n') ++line;
    };
    while (i < s.size()) {
        const char c = s[i];
        if (c == '\n') { ++line; ++i; line_start = true; continue; }
        if (c == ' ' || c == '\t' || c == '\r' || c == '\f' || c == '\v') { ++i; continue; }
        if (c == '\\') {
            std::size_t k = i + 1;
            while (k < s.size() && (s[k] == ' ' || s[k] == '\t' || s[k] == '\r')) ++k;
            if (k < s.size() && s[k] == '\n') { ++line; i = k + 1; continue; }   // continuation
            ++st.stray_backslashes;
            st.stray_backslash_lines.push_back(line);
            push(TokenKind::Punct, i, i + 1, line);
            ++i; line_start = false; continue;
        }
        if (c == '/' && i + 1 < s.size() && s[i + 1] == '/') {
            const auto e = s.find('\n', i);
            ++st.comment_lines;
            i = e == std::string_view::npos ? s.size() : e;
            continue;
        }
        if (c == '/' && i + 1 < s.size() && s[i + 1] == '*') {
            const auto e = s.find("*/", i + 2);
            const auto stop = e == std::string_view::npos ? s.size() : e + 2;
            if (e == std::string_view::npos) st.unterminated = true;
            const auto before = line;
            count_newlines(i, stop);
            st.comment_lines += line - before + 1;
            i = stop;
            continue;
        }
        if (c == '#' && line_start) {
            // The directive ends at a newline not preceded by a continuation.
            // Comments inside it are kept as text; the include parser strips them.
            const auto b = i;
            const auto ln = line;
            std::size_t k = i;
            while (k < s.size()) {
                if (s[k] == '\n') {
                    std::size_t back = k;
                    while (back > b && (s[back - 1] == '\r' || s[back - 1] == ' ' || s[back - 1] == '\t')) --back;
                    if (back > b && s[back - 1] == '\\') { ++line; ++k; continue; }
                    break;
                }
                if (s[k] == '/' && k + 1 < s.size() && s[k + 1] == '*') {
                    const auto e = s.find("*/", k + 2);
                    const auto stop = e == std::string_view::npos ? s.size() : e + 2;
                    count_newlines(k, stop);
                    k = stop;
                    continue;
                }
                ++k;
            }
            push(TokenKind::Preprocessor, b, k, ln);
            i = k;
            continue;
        }
        line_start = false;
        // Literals with optional encoding prefix: u8 u U L, and raw R.
        if (ident_start(c)) {
            std::size_t k = i;
            while (k < s.size() && ident_char(s[k])) ++k;
            const auto word = s.substr(i, k - i);
            const bool prefix = word == "u8" || word == "u" || word == "U" || word == "L";
            const bool raw = word == "R" || word == "u8R" || word == "uR" || word == "UR" || word == "LR";
            if (k < s.size() && s[k] == '"' && raw) {
                // R"delim( ... )delim"
                const auto open = s.find('(', k + 1);
                if (open == std::string_view::npos || open - k - 1 > 16) { push(TokenKind::Identifier, i, k, line); i = k; continue; }
                const std::string close = ")" + std::string(s.substr(k + 1, open - k - 1)) + "\"";
                const auto e = s.find(close, open + 1);
                const auto stop = e == std::string_view::npos ? s.size() : e + close.size();
                if (e == std::string_view::npos) st.unterminated = true;
                const auto ln = line;
                count_newlines(i, stop);
                push(TokenKind::String, i, stop, ln);
                i = stop;
                continue;
            }
            if (k < s.size() && (s[k] == '"' || s[k] == '\'') && prefix) {
                i = k;   // lex the literal below, then widen it to include the prefix
                const auto b = k - word.size();
                const char q = s[i];
                std::size_t e = i + 1;
                while (e < s.size() && s[e] != q && s[e] != '\n') e += (s[e] == '\\' && e + 1 < s.size()) ? 2 : 1;
                if (e >= s.size() || s[e] != q) st.unterminated = true;
                const auto stop = std::min(e + 1, s.size());
                push(q == '"' ? TokenKind::String : TokenKind::Char, b, stop, line);
                i = stop;
                continue;
            }
            push(TokenKind::Identifier, i, k, line);
            i = k;
            continue;
        }
        if (digit(c) || (c == '.' && i + 1 < s.size() && digit(s[i + 1]))) {
            std::size_t k = i + 1;
            while (k < s.size()) {
                const char d = s[k];
                if (ident_char(d) || d == '.') { ++k; continue; }
                if (d == '\'' && k + 1 < s.size() && ident_char(s[k + 1])) { k += 2; continue; }   // 1'000
                if ((d == '+' || d == '-') && (s[k - 1] == 'e' || s[k - 1] == 'E' || s[k - 1] == 'p' || s[k - 1] == 'P')) { ++k; continue; }
                break;
            }
            push(TokenKind::Number, i, k, line);
            i = k;
            continue;
        }
        if (c == '"' || c == '\'') {
            std::size_t e = i + 1;
            while (e < s.size() && s[e] != c && s[e] != '\n') e += (s[e] == '\\' && e + 1 < s.size()) ? 2 : 1;
            if (e >= s.size() || s[e] != c) st.unterminated = true;
            const auto stop = std::min(e + 1, s.size());
            push(c == '"' ? TokenKind::String : TokenKind::Char, i, stop, line);
            i = stop;
            continue;
        }
        // Punctuation: the multi-character operators that matter for parsing.
        static constexpr std::string_view three[] = {"<<=", ">>=", "...", "->*", "<=>"};
        static constexpr std::string_view two[] = {"::", "->", "++", "--", "<<", ">>", "<=", ">=", "==", "!=", "&&", "||",
                                                   "+=", "-=", "*=", "/=", "%=", "&=", "|=", "^=", ".*", "##"};
        std::size_t len = 1;
        for (auto t : three) if (s.substr(i, 3) == t) { len = 3; break; }
        if (len == 1) for (auto t : two) if (s.substr(i, 2) == t) { len = 2; break; }
        push(TokenKind::Punct, i, i + len, line);
        i += len;
    }
    return out;
}

// Name and argument of a preprocessor token: "#  include <x>" -> {"include", "<x>"}.
struct Directive { std::string_view name; std::string_view argument; };
inline Directive parse_directive(std::string_view text) noexcept {
    std::size_t i = 1;
    while (i < text.size() && (text[i] == ' ' || text[i] == '\t')) ++i;
    std::size_t k = i;
    while (k < text.size() && detail::ident_char(text[k])) ++k;
    auto arg = text.substr(k);
    while (!arg.empty() && (arg.front() == ' ' || arg.front() == '\t')) arg.remove_prefix(1);
    while (!arg.empty() && (arg.back() == ' ' || arg.back() == '\t' || arg.back() == '\r' || arg.back() == '\n')) arg.remove_suffix(1);
    return {text.substr(i, k - i), arg};
}

// Lexed files, computed once and shared by every section.
struct LexedSet {
    const SourceSet* sources = nullptr;
    std::vector<std::vector<Token>> tokens;
    std::vector<LexStats> stats;
    static LexedSet build(const SourceSet& set, const CancelToken* cancel = nullptr) {
        LexedSet l;
        l.sources = &set;
        l.tokens.resize(set.size());
        l.stats.resize(set.size());
        for (std::size_t i = 0; i < set.size(); ++i) {
            if (cancel && cancel->cancelled()) break;
            l.tokens[i] = lex(set[i], &l.stats[i]);
        }
        return l;
    }
};

// What kind of scope a '{' opens. Used by the source, symbol and dead-code sections.
enum class Scope : std::uint8_t { Namespace, Type, Function, Other };
inline std::vector<Scope> brace_scopes(const SourceFile& f, const std::vector<Token>& t) {
    // For every '{' token, the kind of scope it opens (other tokens: Other).
    std::vector<Scope> kind(t.size(), Scope::Other);
    for (std::size_t i = 0; i < t.size(); ++i) {
        if (t[i].kind != TokenKind::Punct || t[i].text(f) != "{") continue;
        // Walk back over the head of the declaration.
        std::size_t k = i;
        int angle = 0, paren = 0;
        bool saw_paren = false, saw_type_kw = false, saw_namespace = false, saw_eq = false;
        while (k > 0) {
            --k;
            const auto& tk = t[k];
            const auto x = tk.text(f);
            if (tk.kind == TokenKind::Preprocessor) break;
            if (tk.kind == TokenKind::Punct) {
                if (x == ";" || x == "}" || (x == "{" && paren == 0)) break;
                if (x == ")") { ++paren; saw_paren = true; continue; }
                if (x == "(") { if (paren == 0) break; --paren; continue; }
                if (x == ">") { ++angle; continue; }
                if (x == "<") { if (angle) --angle; continue; }
                if (x == "=" && paren == 0) saw_eq = true;
                continue;
            }
            if (paren) continue;
            if (x == "namespace") saw_namespace = true;
            if (x == "class" || x == "struct" || x == "union" || x == "enum") saw_type_kw = true;
        }
        if (saw_namespace && !saw_paren) kind[i] = Scope::Namespace;
        else if (saw_eq) kind[i] = Scope::Other;                  // initializer or lambda in an initializer
        else if (saw_type_kw && !saw_paren) kind[i] = Scope::Type;
        else if (saw_paren) kind[i] = Scope::Function;            // function, lambda, if/for/while/switch/catch
        else kind[i] = Scope::Other;
    }
    return kind;
}

// Name of the namespace or type a '{' opens ("" for an anonymous namespace,
// "(anonymous)" marker returned as "<anon>").
inline std::string scope_name(const SourceFile& f, const std::vector<Token>& t, std::size_t brace, Scope kind) {
    if (kind == Scope::Namespace) {
        std::size_t k = brace;
        std::string name;
        while (k > 0) {
            --k;
            const auto x = t[k].text(f);
            if (x == "namespace") break;
            if (t[k].kind == TokenKind::Identifier && x != "inline") name = std::string(x) + (name.empty() ? "" : "::" + name);
        }
        return name.empty() ? "<anon>" : name;
    }
    if (kind == Scope::Type) {
        // struct NAME [final] [: bases] {  -> the identifier right after the keyword
        std::size_t k = brace;
        std::string candidate;
        while (k > 0) {
            --k;
            const auto x = t[k].text(f);
            if (x == ";" || x == "}" || x == "{") break;
            if ((x == "struct" || x == "class" || x == "union" || x == "enum") && k + 1 < brace) {
                std::size_t n = k + 1;
                if (t[n].text(f) == "class" || t[n].text(f) == "struct") ++n;    // enum class
                while (n < brace && t[n].kind == TokenKind::Identifier &&
                       (t[n].text(f) == "alignas" || t[n].text(f).starts_with("__declspec") || t[n].text(f).ends_with("_API"))) ++n;
                if (n < brace && t[n].kind == TokenKind::Identifier) {
                    candidate = std::string(t[n].text(f));
                    // struct Outer::Inner { ... } defines Inner, not Outer.
                    while (n + 2 < brace && t[n + 1].text(f) == "::" && t[n + 2].kind == TokenKind::Identifier) {
                        n += 2;
                        candidate += "::" + std::string(t[n].text(f));
                    }
                    // Specializations keep their arguments: hash<Foo> and hash<Bar> differ.
                    if (n + 1 < brace && t[n + 1].text(f) == "<") {
                        int depth = 0;
                        for (std::size_t q = n + 1; q < brace; ++q) {
                            const auto y = t[q].text(f);
                            candidate += std::string(y);
                            if (y == "<") ++depth;
                            else if (y == ">" && --depth == 0) break;
                            else if (y == ">>" && (depth -= 2) <= 0) break;
                        }
                    }
                }
            }
        }
        return candidate;
    }
    return {};
}

// Walks a token list keeping the stack of open scopes and their names.
struct ScopeFrame { Scope kind; std::string name; std::size_t open_token; };
class ScopeWalker {
public:
    ScopeWalker(const SourceFile& f, const std::vector<Token>& t) : f_(f), t_(t), kinds_(brace_scopes(f, t)) {}
    // Call for every token in order, before looking at it.
    void step(std::size_t i) {
        const auto& tok = t_[i];
        if (tok.kind != TokenKind::Punct) return;
        const auto x = tok.text(f_);
        if (x == "{") stack_.push_back({kinds_[i], scope_name(f_, t_, i, kinds_[i]), i});
        else if (x == "}" && !stack_.empty()) stack_.pop_back();
    }
    [[nodiscard]] const std::vector<ScopeFrame>& stack() const noexcept { return stack_; }
    [[nodiscard]] Scope kind_of(std::size_t brace) const noexcept { return kinds_[brace]; }
    [[nodiscard]] bool in_function() const noexcept {
        return std::any_of(stack_.begin(), stack_.end(), [](const ScopeFrame& s) { return s.kind == Scope::Function; });
    }
    [[nodiscard]] bool in_anonymous_namespace() const noexcept {
        return std::any_of(stack_.begin(), stack_.end(), [](const ScopeFrame& s) { return s.kind == Scope::Namespace && s.name == "<anon>"; });
    }
    // "a::b::Type" for the enclosing namespaces and types; empty at global scope.
    [[nodiscard]] std::string qualified() const {
        std::string q;
        for (const auto& s : stack_)
            if ((s.kind == Scope::Namespace || s.kind == Scope::Type) && !s.name.empty())
                q += (q.empty() ? "" : "::") + s.name;
        return q;
    }
private:
    const SourceFile& f_;
    const std::vector<Token>& t_;
    std::vector<Scope> kinds_;
    std::vector<ScopeFrame> stack_;
};

// A section's result: its findings, a few named numbers and how it finished.
enum class RunStatus : std::uint8_t { Complete, Partial, Cancelled, Failed, NotRun };
[[nodiscard]] constexpr std::string_view to_string(RunStatus s) noexcept {
    switch (s) {
    case RunStatus::Complete: return "complete";
    case RunStatus::Partial: return "partial";
    case RunStatus::Cancelled: return "cancelled";
    case RunStatus::Failed: return "failed";
    case RunStatus::NotRun: return "not run";
    }
    return "unknown";
}
struct Metric { std::string name; std::uint64_t value; };
struct SectionResult {
    std::string section;
    RunStatus status = RunStatus::NotRun;
    std::string status_reason;
    Findings findings;
    std::vector<Metric> metrics;
    double milliseconds = 0;
    void metric(std::string name, std::uint64_t value) { metrics.push_back({std::move(name), value}); }
};

} // namespace mtb::audit
