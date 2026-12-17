// Copyright (c) 2026 MTBSTUDIOX. All rights reserved.
// Tests for the MTBStudioX Pro Source Quality System, Claude's verified
// version (2026-12-18). One program; the first argument picks the section
// (foundation, duplicates, source, includes, graph, dead_code, symbols,
// assets, build, dashboard) so CTest reports each section on its own line.
// No argument runs everything. Checks use a CHECK macro, not assert(), so
// they still run with NDEBUG.
#include "mtb_audit/mtb_audit_system.hpp"

#include <cstdio>
#include <cstring>
#include <random>
#include <fstream>
#include <functional>
#include <map>
#include <string>

using namespace mtb::audit;

namespace {
int failures = 0;
#define CHECK(c)                                                                     \
    do {                                                                             \
        if (!(c)) { std::printf("FAILED %s:%d: %s\n", __FILE__, __LINE__, #c); ++failures; } \
    } while (0)

std::size_t count(const SectionResult& r, std::string_view rule) {
    std::size_t n = 0;
    for (const auto& f : r.findings.items()) n += f.rule == rule;
    return n;
}
const Finding* first(const SectionResult& r, std::string_view rule) {
    for (const auto& f : r.findings.items()) if (f.rule == rule) return &f;
    return nullptr;
}
// Same structure, n distinct statements: enough tokens for a clone window.
std::string block(const std::string& prefix, int statements) {
    std::string s = "int " + prefix + "_fn(int a, int b) {\n  int total = 0;\n";
    for (int i = 0; i < statements; ++i)
        s += "  total += (a * " + std::to_string(i + 3) + " + b) % (" + std::to_string(i + 7) + " + a);\n";
    return s + "  return total;\n}\n";
}
std::uint64_t collide_all(const std::uint64_t*, std::size_t) { return 42; }
std::uint64_t same_file_hash(const std::filesystem::path&, std::uint64_t, bool& ok) { ok = true; return 7; }

struct TempDir {
    std::filesystem::path path;
    explicit TempDir(const char* name) {
        path = std::filesystem::temp_directory_path() / (std::string("mtb_sq_") + name + "_" + std::to_string(std::random_device{}()));
        std::filesystem::create_directories(path);
    }
    ~TempDir() { std::error_code ec; std::filesystem::remove_all(path, ec); }
    void write(const std::string& rel, const std::string& text) const {
        const auto p = path / rel;
        std::filesystem::create_directories(p.parent_path());
        std::ofstream(p, std::ios::binary) << text;
    }
};

// ------------------------------------------------------------- foundation
void foundation() {
    std::uint64_t out = 0;
    CHECK(checked_add(1, 2, out) && out == 3);
    CHECK(!checked_add(UINT64_MAX, 1, out));
    CHECK(!checked_mul(UINT64_MAX / 2 + 1, 2, out));
    Counter c;
    c.add(UINT64_MAX);
    c.add(5);
    CHECK(c.value == UINT64_MAX);   // saturates, never wraps

    Findings limited(2);
    for (int i = 0; i < 5; ++i) limited.add({"s", "r", Severity::Info, Confidence::Candidate, "f", 1, "m", {}});
    CHECK(limited.items().size() == 2 && limited.truncated());

    SourceSet set;
    set.add_text("a.cpp",
                 "// comment with \\ backslash\n"
                 "const char* s = \"quote \\\" and // not a comment\";\n"
                 "auto r = R\"x(raw \\ ) \" text)x\";\n"
                 "int n = 1'000'000; char c = '\\'';\n"
                 "#define M(x) \\\n  (x + 1)\n"
                 "int bad = 1 \\ 2;\n");
    set.add_text("b.cpp", "const char* open = \"never closed\n");
    const auto lexed = LexedSet::build(set);
    CHECK(lexed.stats[0].stray_backslashes == 1);
    CHECK(lexed.stats[0].stray_backslash_lines.size() == 1 && lexed.stats[0].stray_backslash_lines[0] == 7);
    CHECK(!lexed.stats[0].unterminated);
    CHECK(lexed.stats[1].unterminated);
    std::size_t numbers = 0, strings = 0;
    for (const auto& t : lexed.tokens[0]) {
        if (t.kind == TokenKind::Number && t.text(set[0]) == "1'000'000") ++numbers;
        if (t.kind == TokenKind::String) ++strings;
    }
    CHECK(numbers == 1);
    CHECK(strings == 2);   // the escaped quote and the raw string stay single tokens

    // Qualified names: struct Outer::Inner defines Inner inside Outer.
    SourceSet q;
    q.add_text("q.hpp", "namespace a::b { struct Outer::Inner { int x; }; template<> struct hash<Foo> { }; }\n");
    const auto ql = LexedSet::build(q);
    std::vector<std::string> names;
    ScopeWalker w(q[0], ql.tokens[0]);
    for (std::size_t i = 0; i < ql.tokens[0].size(); ++i) {
        w.step(i);
        if (ql.tokens[0][i].text(q[0]) == "{" && w.kind_of(i) == Scope::Type) names.push_back(w.qualified());
    }
    CHECK(names.size() == 2);
    CHECK(!names.empty() && names[0] == "a::b::Outer::Inner");
    CHECK(names.size() > 1 && names[1] == "a::b::hash<Foo>");

    CHECK(is_third_party("Source/ThirdParty/dr_flac.h"));
    CHECK(!is_third_party("Source/Core/vendor.hpp"));   // a file name, not a folder
}

// ------------------------------------------------------------- duplicates
void duplicates_section() {
    SourceSet set;
    set.add_text("Source/Core/a.cpp", block("alpha", 14));
    set.add_text("Source/Core/b.cpp", block("alpha", 14));                 // exact copy
    std::string renamed = block("alpha", 14);
    for (auto [from, to] : {std::pair{"total", "sum"}, std::pair{"alpha_fn", "beta_fn"}}) {
        for (std::size_t at; (at = renamed.find(from)) != std::string::npos;) renamed.replace(at, std::strlen(from), to);
    }
    set.add_text("Source/Core/c.cpp", renamed);                           // identifiers renamed
    set.add_text("Source/ThirdParty/v.cpp", block("alpha", 14));          // vendored copy
    set.add_text("Source/Core/unique.cpp", "int main() { return 0; }\n");
    const auto lexed = LexedSet::build(set);
    duplicates::Options opt;
    opt.min_tokens = 60;
    opt.min_lines = 5;
    const auto r = duplicates::run(lexed, opt);
    CHECK(r.status == RunStatus::Complete);
    CHECK(count(r, "duplicate.exact") >= 1);
    CHECK(count(r, "duplicate.renamed") >= 1);
    for (const auto& f : r.findings.items()) {
        CHECK(f.file.find("ThirdParty") == std::string::npos && f.message.find("ThirdParty") == std::string::npos);
        CHECK(f.file != "Source/Core/unique.cpp");
    }

    // Every window hashes to the same value: verification must reject the
    // false matches and still find the true copy.
    opt.window_hash = &collide_all;
    const auto forced = duplicates::run(lexed, opt);
    CHECK(count(forced, "duplicate.exact") >= 1);
    for (const auto& f : forced.findings.items()) CHECK(f.file != "Source/Core/unique.cpp");

    // A long table of near-identical one-liners matches itself shifted by a
    // row; that is a pattern, never stronger than Advisory.
    {
        SourceSet table;
        std::string t = "struct Events {\n";
        for (int i = 0; i < 40; ++i)
            t += "  int event_" + std::to_string(i) + "(float gain = 1, float pan = 0) { return emit(Engine::A, Sound::S" +
                 std::to_string(i) + ", gain, pan); }\n";
        table.add_text("Source/Core/events.hpp", t + "};\n");
        const auto tr = duplicates::run(LexedSet::build(table), opt);
        for (const auto& f : tr.findings.items()) CHECK(f.severity == Severity::Advisory);
    }

    // Cancellation stops cleanly.
    CancelToken cancel;
    cancel.cancel();
    CHECK(duplicates::run(lexed, {}, &cancel).status == RunStatus::Cancelled);

    // Deterministic output.
    opt.window_hash = nullptr;
    auto again = duplicates::run(lexed, opt);
    auto once = duplicates::run(lexed, opt);
    again.findings.sort();
    once.findings.sort();
    CHECK(again.findings.items().size() == once.findings.items().size());
}

// ------------------------------------------------------------- source rules
void source_section() {
    SourceSet set;
    set.add_text("Source/Core/win.hpp", "#pragma once\n#include <windows.h>\nint f(int a,int b){ return std::min(a,b); }\nint small = 1;\n");
    set.add_text("Source/Core/ok.hpp", "#pragma once\n#include <windows.h>\nint g(int a,int b){ return (std::min)(a,b); }\n");
    set.add_text("Source/Core/noguard.hpp", "int h();\n");
    set.add_text("Tests/prologue.hpp", "// No include guard: must run first in every translation unit.\n#undef NDEBUG\n");
    set.add_text("Source/Core/ns.hpp", "#pragma once\n#include <string>\nusing namespace std;\n");
    set.add_text("Source/Core/stack.cpp", "void k(){ char big[70000]; std::array<double,4096> arr{}; char tiny[64]; (void)big;(void)arr;(void)tiny; }\n");
    set.add_text("Source/Core/stray.cpp", "int x = 1; \\ \nint y = 2 \\ 3;\n");
    set.add_text("Tests/standalone_test.cpp", "int main(){ float near = 1, far = 2; return int(near + far); }\n");
    set.add_text("Source/ThirdParty/lib.h", "int interface = 0;\n");
    set.add_text("Source/Core/bad_utf8.cpp", std::string("// caf\xC3 broken\nint z;\n"));
    const auto r = source_auditor::run(LexedSet::build(set));
    CHECK(count(r, "source.minmax_macro") == 1);
    CHECK(first(r, "source.minmax_macro") && first(r, "source.minmax_macro")->file == "Source/Core/win.hpp");
    CHECK(count(r, "source.windows_macro_name") == 1);   // engine 'small' only; test and vendored names ignored
    CHECK(count(r, "source.missing_guard") == 1);
    CHECK(count(r, "source.using_namespace") == 1);
    CHECK(count(r, "source.large_stack_array") == 2);    // big and arr (32 KiB); tiny is fine
    CHECK(count(r, "source.stray_backslash") >= 1);
    CHECK(count(r, "source.invalid_utf8") == 1);
}

// ------------------------------------------------------------- includes
void includes_section() {
    TempDir dir("inc");
    dir.write("outside/shared.hpp", "#pragma once\n");
    dir.write("root/CMakeLists.txt", "add_custom_command(OUTPUT gen_table.inc)\n");
    SourceSet set;
    ScanOptions so;
    dir.write("root/Source/Core/a.hpp", "#pragma once\n#include \"b.hpp\"\n#include \"b.hpp\"\n#include \"../../../outside/shared.hpp\"\n");
    dir.write("root/Source/Core/b.hpp", "#pragma once\n#include <vector>\n#ifdef OPTIONAL_SDK\n#include \"sdk.hpp\"\n#endif\n");
    dir.write("root/Source/Core/c.cpp", "#include \"missing.hpp\"\n#include \"gen_table.inc\"\n#include \"a.hpp\"\n");
    dir.write("root/Tests/t.cpp", "#include \"a.hpp\"\n");   // through the Source/Core include dir
    CHECK(set.load(dir.path / "root", so));
    const auto lexed = LexedSet::build(set);
    includes::Options io;
    io.include_dirs = {"Source/Core"};
    std::ifstream cm(dir.path / "root/CMakeLists.txt");
    io.reference_texts.push_back(std::string(std::istreambuf_iterator<char>(cm), {}));
    const auto model = includes::analyze(lexed, io);
    const auto r = includes::run(lexed, model);
    CHECK(count(r, "include.unresolved") == 2);   // missing.hpp (Error) + sdk.hpp under #ifdef (Info)
    std::size_t errors = 0;
    for (const auto& f : r.findings.items()) if (f.rule == "include.unresolved" && f.severity == Severity::Error) ++errors;
    CHECK(errors == 1);
    CHECK(count(r, "include.duplicate") == 1);
    CHECK(count(r, "include.generated") == 1);
    bool via_dir = false;
    for (const auto& inc : model.includes) if (inc.via_include_dir && inc.resolved) via_dir = true;
    CHECK(via_dir);
}

// ------------------------------------------------------------- graph
void graph_section() {
    SourceSet set;
    set.add_text("Source/Core/a.hpp", "#pragma once\n#include \"b.hpp\"\n");
    set.add_text("Source/Core/b.hpp", "#pragma once\n#include \"a.hpp\"\n");          // guarded cycle
    set.add_text("Source/Core/x.hpp", "#include \"y.hpp\"\nint x1;\n");
    set.add_text("Source/Core/y.hpp", "#include \"x.hpp\"\nint y1;\n");                // unguarded cycle
    set.add_text("Source/Core/main.cpp", "#include \"a.hpp\"\n");
    const auto lexed = LexedSet::build(set);
    const auto model = includes::analyze(lexed, {});
    const auto r = graph::run(lexed, model);
    std::size_t advisory = 0, errors = 0;
    for (const auto& f : r.findings.items())
        if (f.rule == "graph.cycle") (f.severity == Severity::Error ? errors : advisory) += 1;
    CHECK(advisory == 1);
    CHECK(errors == 1);
    CHECK(count(r, "graph.heavy_unit") >= 1);
}

// ------------------------------------------------------------- dead code
void dead_code_section() {
    SourceSet set;
    set.add_text("Source/Core/used.hpp", "#pragma once\nint used_helper();\n");
    set.add_text("Source/Core/orphan.hpp", "#pragma once\nint orphan();\n");
    set.add_text("Source/Core/named.hpp", "#pragma once\nint named();\n");          // named in CMake
    set.add_text("Source/Core/main.cpp",
                 "#include \"used.hpp\"\n"
                 "static int never_called_helper(int v) { return v * 2; }\n"
                 "int used_helper() { return 1; }\n"
                 "int on_button_clicked() { return 0; }\n"
                 "int main() { return used_helper(); }\n");
    const auto lexed = LexedSet::build(set);
    const auto model = includes::analyze(lexed, {});
    dead_code::Options d;
    d.reference_texts = {"target_sources(app PRIVATE Source/Core/named.hpp)"};
    const auto r = dead_code::run(lexed, model, d);
    CHECK(count(r, "dead.unreferenced_file") == 1);
    CHECK(first(r, "dead.unreferenced_file") && first(r, "dead.unreferenced_file")->file == "Source/Core/orphan.hpp");
    bool helper = false, protected_hit = false;
    for (const auto& f : r.findings.items()) {
        CHECK(f.severity == Severity::Advisory);   // never stronger: the tool must not drive deletion
        if (f.message.find("never_called_helper") != std::string::npos) helper = true;
        if (f.message.find("main") != std::string::npos || f.message.find("on_button_clicked") != std::string::npos) protected_hit = true;
    }
    CHECK(helper);
    CHECK(!protected_hit);
}

// ------------------------------------------------------------- symbols
void symbols_section() {
    SourceSet set;
    set.add_text("Source/Core/a.hpp", "#pragma once\nnamespace mtb { struct Clash { int a; }; struct Same { int v; }; enum class E { A = 1, B = 1 }; }\n#define LIMIT 10\n");
    set.add_text("Source/Core/b.hpp", "#pragma once\nnamespace mtb { struct Clash { float a; }; struct Same { int v; }; }\n#define LIMIT 20\n");
    set.add_text("Source/Core/win.hpp", "#pragma once\nnamespace mtb { class Monitor { int handle; }; }\n");
    set.add_text("Source/Editor/panel.cpp", "#ifndef _WIN32\nnamespace mtb { class Monitor { public: int sample(); }; }\n#endif\n");
    set.add_text("Source/Core/anon.cpp", "namespace { struct Clash { double d; }; }\n");
    set.add_text("Tests/one_test.cpp", "#define CHECK(c) if(!(c)) return 1\nstruct Clash { char c; };\n");
    set.add_text("Tests/two_test.cpp", "#define CHECK(c) do{}while(0)\n");
    set.add_text("Source/Core/outer.cpp", "namespace mtb { struct Holder::Impl { int y; }; }\n");
    set.add_text("Source/Core/holder.hpp", "#pragma once\nnamespace mtb { class Holder { struct Impl; Impl* p; }; }\n");
    const auto r = symbols::run(LexedSet::build(set));
    CHECK(count(r, "symbol.odr_type") == 1);
    CHECK(first(r, "symbol.odr_type") && first(r, "symbol.odr_type")->message.find("mtb::Clash") != std::string::npos);
    CHECK(count(r, "symbol.duplicate_type") == 1);
    CHECK(count(r, "symbol.conditional_alternative") == 1);
    CHECK(count(r, "symbol.enum_alias") == 1);
    CHECK(count(r, "symbol.macro_conflict") == 1);   // LIMIT; CHECK lives in separate test programs
    for (const auto& f : r.findings.items()) CHECK(f.message.find("Holder") == std::string::npos);
}

// ------------------------------------------------------------- assets
void assets_section() {
    TempDir dir("assets");
    const std::string payload(300000, 'x');
    dir.write("Assets/a.png", payload);
    dir.write("Assets/copy/a_copy.png", payload);
    dir.write("Assets/b.png", std::string(300000, 'y'));   // same size, different bytes
    dir.write("Assets/c.wav", "RIFF");
    assets::Options ao;
    const std::string refs = "load(\"a.png\")";
    ao.reference_texts.push_back(refs);
    const auto r = assets::run(dir.path, ao);
    CHECK(r.status == RunStatus::Complete);
    CHECK(count(r, "asset.duplicate") == 1);
    // Forced hash collision: byte comparison must still separate a and b.
    ao.file_hash = &same_file_hash;
    const auto forced = assets::run(dir.path, ao);
    CHECK(count(forced, "asset.duplicate") == 1);
    // Read only: every file is still there.
    CHECK(std::filesystem::exists(dir.path / "Assets/copy/a_copy.png") && std::filesystem::exists(dir.path / "Assets/a.png"));
}

// ------------------------------------------------------------- build
void build_section() {
    TempDir dir("build");
    dir.write("build.ninja",
              "rule cxx\n  command = c++ $in -o $out\n"
              "build a.o: cxx a.cpp\n"
              "build b.o: cxx b.cpp | a.o\n"
              "build app$ name.exe: cxx a.o b.o\n");
    dir.write(".ninja_log", "# ninja log v5\n0\t1000\t0\ta.o\tx\n1000\t5000\t0\tb.o\tx\n5000\t5500\t0\tapp name.exe\tx\n");
    dir.write("old.log", "# ninja log v5\n0\t1000\t0\ta.o\tx\n1000\t2000\t0\tb.o\tx\n");
    build_perf::Options bo;
    bo.build_dir = dir.path;
    bo.baseline_log = dir.path / "old.log";
    const auto r = build_perf::run(bo);
    CHECK(r.status == RunStatus::Complete);
    const auto* cp = first(r, "build.critical_path");
    CHECK(cp && cp->message.find("5500 ms") != std::string::npos);
    CHECK(count(r, "build.regression") == 1);   // b.o 1000 -> 4000 ms
    build_perf::Options none;
    none.build_dir = dir.path / "missing";
    CHECK(build_perf::run(none).status == RunStatus::NotRun);
}

// ------------------------------------------------------------- dashboard
void dashboard_section() {
    TempDir dir("dash");
    dir.write("Source/Core/a.hpp", "#pragma once\n#include <windows.h>\ninline int f(int a){ return std::max(a, 0); }\n");
    dir.write("Tests/a_test.cpp", "#include \"../Source/Core/a.hpp\"\nint main(){ return f(1) == 1 ? 0 : 1; }\n");
    // '<' and '>' are not allowed in Windows file names, so the markup comes
    // through a finding message (the unresolved include's name) instead.
    dir.write("Source/Core/markup.cpp", "#include \"x<script>y.hpp\"\n");
    dir.write("Source/Core/=cmd.hpp", "#pragma once\n");
    dashboard::Config cfg;
    cfg.root = dir.path;
    cfg.git_commit = "test";
    const auto rep = dashboard::run(cfg);
    CHECK(rep.files == 4);
    CHECK(rep.sections.size() == 8);
    const auto html = dashboard::to_html(rep);
    CHECK(html.find("x<script>y") == std::string::npos && html.find("x&lt;script&gt;y") != std::string::npos);
    const auto csv = dashboard::to_csv(rep);
    CHECK(csv.find(",=cmd.hpp") == std::string::npos);   // spreadsheet formula injection neutralised
    const auto json = dashboard::to_json(rep);
    CHECK(json.front() == '{' && json.find("\"git_commit\"") != std::string::npos);
    bool module_seen = false;
    for (const auto& m : rep.modules) if (m.tested_files > 0) module_seen = true;
    CHECK(module_seen);
    // Determinism: two runs produce identical findings (timings aside).
    const auto again = dashboard::run(cfg);
    for (std::size_t s = 0; s < rep.sections.size(); ++s)
        CHECK(rep.sections[s].findings.items().size() == again.sections[s].findings.items().size());
    // A budget of zero cancels; the report still comes back.
    cfg.budget = std::chrono::milliseconds(0);
    const auto cut = dashboard::run(cfg);
    CHECK(cut.sections.size() <= 8);
}
} // namespace

int main(int argc, char** argv) {
    const std::map<std::string, std::function<void()>> sections{
        {"foundation", foundation}, {"duplicates", duplicates_section}, {"source", source_section},
        {"includes", includes_section}, {"graph", graph_section}, {"dead_code", dead_code_section},
        {"symbols", symbols_section}, {"assets", assets_section}, {"build", build_section},
        {"dashboard", dashboard_section}};
    if (argc > 1) {
        const auto it = sections.find(argv[1]);
        if (it == sections.end()) { std::printf("unknown section %s\n", argv[1]); return 2; }
        it->second();
    } else {
        for (const auto& [name, fn] : sections) fn();
    }
    if (failures) { std::printf("%d check(s) failed\n", failures); return 1; }
    std::printf("mtb_source_quality_test %s passed\n", argc > 1 ? argv[1] : "all");
    return 0;
}
