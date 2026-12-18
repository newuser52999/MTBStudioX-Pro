#pragma once
// Section 9: unified dashboard.
//
// Loads and lexes the source once, runs every section (independent ones in
// parallel) under one time budget with cancellation, rates each engine
// module, and writes the report as JSON, CSV, HTML and Markdown. Module
// health is "unknown" when no test includes the module: untested code is
// never shown as healthy.
#include "mtb_asset_duplicates.hpp"
#include "mtb_build_performance.hpp"
#include "mtb_dead_code.hpp"
#include "mtb_dependency_graph.hpp"
#include "mtb_dup_detector.hpp"
#include "mtb_include_analyzer.hpp"
#include "mtb_source_auditor.hpp"
#include "mtb_symbol_conflicts.hpp"

#include <chrono>
#include <condition_variable>
#include <ctime>
#include <future>
#include <map>
#include <mutex>
#include <sstream>
#include <thread>

namespace mtb::audit::dashboard {

struct Config {
    std::filesystem::path root;                 // e.g. WindowsNext
    std::filesystem::path asset_root;           // empty: same as root
    std::vector<std::string> include_dirs{"Source/Core", "Source/AppShell", "Source", "Tests", "tools/source_quality/include"};
    std::vector<std::filesystem::path> reference_files;   // CMakeLists.txt, workflows, scripts
    std::string git_commit = "unknown";
    std::chrono::milliseconds budget{std::chrono::minutes(10)};
    ScanOptions scan;
    duplicates::Options duplicates;
    source_auditor::Options source;
    symbols::Options symbols;
    build_perf::Options build;
    bool run_assets = true;
};

struct ModuleHealth {
    std::string name;
    std::uint32_t files = 0, tested_files = 0, errors = 0, warnings = 0;
    std::string health;   // good, review, attention, unknown
};

struct Report {
    std::string tool, version, root, git_commit, generated_utc;
    std::uint64_t files = 0, bytes = 0;
    std::vector<LoadError> load_errors;
    bool scan_truncated = false;
    std::vector<SectionResult> sections;
    std::vector<ModuleHealth> modules;
    double milliseconds = 0;
};

namespace detail {
inline std::string utc_now() {
    const auto t = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
    std::tm tm{};
#if defined(_WIN32)
    gmtime_s(&tm, &t);
#else
    gmtime_r(&t, &tm);
#endif
    char b[32];
    std::strftime(b, sizeof b, "%Y-%m-%dT%H:%M:%SZ", &tm);
    return b;
}
inline std::string module_of(const std::string& path) {
    // Source/Core/sim_make_runtime.hpp -> "sim_make"; Source/AppShell/x -> "AppShell"
    const std::filesystem::path p(path);
    const auto dir = generic_utf8(p.parent_path());
    if (!dir.ends_with("Source/Core")) {
        const auto slash = dir.find_last_of('/');
        return slash == std::string::npos ? dir : dir.substr(slash + 1);
    }
    const auto stem = generic_utf8(p.stem());
    static constexpr std::string_view two_word[] = {"sim_make", "media_timeline", "video_scene", "stage_play", "blueprint_graph"};
    for (auto w : two_word) if (stem.starts_with(w)) return std::string(w);
    const auto us = stem.find('_');
    return us == std::string::npos ? stem : stem.substr(0, us);
}
inline double ms_since(std::chrono::steady_clock::time_point t0) {
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
}
} // namespace detail

inline Report run(const Config& cfg) {
    const auto t0 = std::chrono::steady_clock::now();
    Report rep;
    rep.tool = std::string(tool_name);
    rep.version = std::string(tool_version);
    rep.root = generic_utf8(cfg.root);
    rep.git_commit = cfg.git_commit;
    rep.generated_utc = detail::utc_now();

    CancelToken cancel;
    // Watchdog: cancels everything when the budget runs out.
    std::mutex mu;
    std::condition_variable cv;
    bool finished = false;
    std::thread watchdog([&] {
        std::unique_lock lock(mu);
        if (!cv.wait_for(lock, cfg.budget, [&] { return finished; })) cancel.cancel();
    });
    struct StopWatchdog {
        std::mutex& m; std::condition_variable& c; bool& f; std::thread& w;
        ~StopWatchdog() { { std::lock_guard l(m); f = true; } c.notify_all(); if (w.joinable()) w.join(); }
    } stop{mu, cv, finished, watchdog};

    SourceSet set;
    set.load(cfg.root, cfg.scan, &cancel);
    rep.files = set.size();
    rep.bytes = set.total_bytes();
    rep.load_errors = set.errors();
    rep.scan_truncated = set.truncated();
    const auto lexed = LexedSet::build(set, &cancel);

    std::vector<std::string> reference_texts;
    for (const auto& p : cfg.reference_files) {
        std::ifstream in(p, std::ios::binary);
        if (!in) continue;
        std::ostringstream s;
        s << in.rdbuf();
        reference_texts.push_back(s.str());
    }

    auto timed = [](auto&& fn) {
        const auto s = std::chrono::steady_clock::now();
        SectionResult r = fn();
        r.milliseconds = detail::ms_since(s);
        return r;
    };
    includes::Options io;
    io.include_dirs = cfg.include_dirs;
    io.reference_texts = reference_texts;
    const auto model = includes::analyze(lexed, io);
    // Independent sections in parallel; each reads shared data only.
    auto f_dup = std::async(std::launch::async, [&] { return timed([&] { return duplicates::run(lexed, cfg.duplicates, &cancel); }); });
    auto f_sym = std::async(std::launch::async, [&] { return timed([&] { return symbols::run(lexed, cfg.symbols, &cancel); }); });
    auto f_assets = std::async(std::launch::async, [&] {
        return timed([&] {
            if (!cfg.run_assets) { SectionResult r; r.section = "assets"; r.status_reason = "disabled"; return r; }
            assets::Options ao;
            for (const auto& t : reference_texts) ao.reference_texts.push_back(t);
            for (std::size_t i = 0; i < set.size(); ++i) ao.reference_texts.push_back(set[i].text);
            return assets::run(cfg.asset_root.empty() ? cfg.root : cfg.asset_root, ao, &cancel);
        });
    });
    rep.sections.push_back(timed([&] { return source_auditor::run(lexed, cfg.source, &cancel); }));
    rep.sections.push_back(timed([&] { return includes::run(lexed, model); }));
    rep.sections.push_back(timed([&] { return graph::run(lexed, model); }));
    rep.sections.push_back(timed([&] {
        dead_code::Options d;
        d.reference_texts = reference_texts;
        return dead_code::run(lexed, model, d, &cancel);
    }));
    rep.sections.push_back(timed([&] { return build_perf::run(cfg.build); }));
    rep.sections.push_back(f_dup.get());
    rep.sections.push_back(f_sym.get());
    rep.sections.push_back(f_assets.get());
    if (cancel.cancelled())
        for (auto& s : rep.sections)
            if (s.status == RunStatus::Complete) { s.status = RunStatus::Partial; s.status_reason = "time budget reached"; }

    // Module health.
    std::map<std::string, ModuleHealth> mods;
    std::vector<bool> tested(set.size(), false);
    for (const auto& inc : model.includes)
        if (inc.resolved && set[inc.file].path.starts_with("Tests/")) tested[inc.target] = true;
    std::map<std::string, std::string> module_of_file;
    for (std::size_t i = 0; i < set.size(); ++i) {
        const auto& p = set[i].path;
        if (!p.starts_with("Source/")) continue;
        auto& m = mods[detail::module_of(p)];
        m.name = detail::module_of(p);
        ++m.files;
        if (tested[i]) ++m.tested_files;
        module_of_file[p] = m.name;
    }
    for (const auto& s : rep.sections)
        for (const auto& f : s.findings.items()) {
            const auto it = module_of_file.find(f.file);
            if (it == module_of_file.end()) continue;
            if (f.severity == Severity::Error) ++mods[it->second].errors;
            else if (f.severity == Severity::Warning) ++mods[it->second].warnings;
        }
    for (auto& [n, m] : mods) {
        (void)n;
        m.health = m.tested_files == 0 ? "unknown" : m.errors ? "attention" : m.warnings ? "review" : "good";
        rep.modules.push_back(m);
    }
    for (auto& s : rep.sections) s.findings.sort();
    rep.milliseconds = detail::ms_since(t0);
    return rep;
}

// ------------------------------------------------------------------ writers
inline std::string json_escape(std::string_view s) {
    std::string r;
    r.reserve(s.size() + 8);
    for (const char ch : s) {
        const auto c = static_cast<unsigned char>(ch);
        switch (c) {
        case '"': r += "\\\""; break;
        case '\\': r += "\\\\"; break;
        case '\n': r += "\\n"; break;
        case '\r': r += "\\r"; break;
        case '\t': r += "\\t"; break;
        default:
            if (c < 0x20) { char b[8]; std::snprintf(b, sizeof b, "\\u%04x", c); r += b; }
            else r.push_back(static_cast<char>(c));
        }
    }
    return r;
}
inline std::string html_escape(std::string_view s) {
    std::string r;
    for (const char c : s) {
        switch (c) {
        case '&': r += "&amp;"; break;
        case '<': r += "&lt;"; break;
        case '>': r += "&gt;"; break;
        case '"': r += "&quot;"; break;
        case '\'': r += "&#39;"; break;
        default: r.push_back(c);
        }
    }
    return r;
}
inline std::string csv_field(std::string_view s) {
    // Quote always; double inner quotes. A leading = + - @ is prefixed with '
    // so spreadsheet programs do not run it as a formula.
    std::string r = "\"";
    if (!s.empty() && (s[0] == '=' || s[0] == '+' || s[0] == '-' || s[0] == '@')) r.push_back('\'');
    for (char c : s) { if (c == '"') r.push_back('"'); r.push_back(c); }
    r.push_back('"');
    return r;
}

inline std::string to_json(const Report& r) {
    std::ostringstream o;
    o << "{\n  \"tool\": \"" << json_escape(r.tool) << "\",\n  \"version\": \"" << json_escape(r.version)
      << "\",\n  \"root\": \"" << json_escape(r.root) << "\",\n  \"git_commit\": \"" << json_escape(r.git_commit)
      << "\",\n  \"generated_utc\": \"" << r.generated_utc << "\",\n  \"files\": " << r.files << ",\n  \"bytes\": " << r.bytes
      << ",\n  \"milliseconds\": " << static_cast<std::uint64_t>(r.milliseconds) << ",\n  \"scan_truncated\": "
      << (r.scan_truncated ? "true" : "false") << ",\n  \"load_errors\": [";
    for (std::size_t i = 0; i < r.load_errors.size(); ++i)
        o << (i ? ", " : "") << "{\"path\": \"" << json_escape(r.load_errors[i].path) << "\", \"reason\": \"" << json_escape(r.load_errors[i].reason) << "\"}";
    o << "],\n  \"modules\": [";
    for (std::size_t i = 0; i < r.modules.size(); ++i) {
        const auto& m = r.modules[i];
        o << (i ? ",\n" : "\n") << "    {\"name\": \"" << json_escape(m.name) << "\", \"files\": " << m.files << ", \"tested_files\": "
          << m.tested_files << ", \"errors\": " << m.errors << ", \"warnings\": " << m.warnings << ", \"health\": \"" << m.health << "\"}";
    }
    o << "\n  ],\n  \"sections\": [";
    for (std::size_t si = 0; si < r.sections.size(); ++si) {
        const auto& s = r.sections[si];
        o << (si ? "," : "") << "\n    {\"section\": \"" << json_escape(s.section) << "\", \"status\": \"" << to_string(s.status)
          << "\", \"status_reason\": \"" << json_escape(s.status_reason) << "\", \"milliseconds\": "
          << static_cast<std::uint64_t>(s.milliseconds) << ", \"findings_total\": " << s.findings.total()
          << ", \"findings_truncated\": " << (s.findings.truncated() ? "true" : "false") << ", \"metrics\": {";
        for (std::size_t mi = 0; mi < s.metrics.size(); ++mi)
            o << (mi ? ", " : "") << "\"" << json_escape(s.metrics[mi].name) << "\": " << s.metrics[mi].value;
        o << "}, \"findings\": [";
        for (std::size_t fi = 0; fi < s.findings.items().size(); ++fi) {
            const auto& f = s.findings.items()[fi];
            o << (fi ? "," : "") << "\n      {\"rule\": \"" << json_escape(f.rule) << "\", \"severity\": \"" << to_string(f.severity)
              << "\", \"confidence\": \"" << to_string(f.confidence) << "\", \"file\": \"" << json_escape(f.file) << "\", \"line\": "
              << f.line << ", \"message\": \"" << json_escape(f.message) << "\", \"evidence\": \"" << json_escape(f.evidence) << "\"}";
        }
        o << "]}";
    }
    o << "\n  ]\n}\n";
    return o.str();
}

inline std::string to_csv(const Report& r) {
    std::ostringstream o;
    o << "section,rule,severity,confidence,file,line,message,evidence\n";
    for (const auto& s : r.sections)
        for (const auto& f : s.findings.items())
            o << csv_field(f.section) << ',' << csv_field(f.rule) << ',' << to_string(f.severity) << ',' << to_string(f.confidence) << ','
              << csv_field(f.file) << ',' << f.line << ',' << csv_field(f.message) << ',' << csv_field(f.evidence) << '\n';
    return o.str();
}

inline std::string to_markdown(const Report& r) {
    std::ostringstream o;
    o << "# Source quality report\n\n" << r.tool << " " << r.version << ", commit `" << r.git_commit << "`, " << r.generated_utc << ".\n"
      << r.files << " files, " << r.bytes / 1024 << " KiB, " << static_cast<std::uint64_t>(r.milliseconds) << " ms.\n\n"
      << "| Section | Status | Findings | Errors | Warnings | Time |\n|---|---|---:|---:|---:|---:|\n";
    for (const auto& s : r.sections) {
        std::uint64_t e = 0, w = 0;
        for (const auto& f : s.findings.items()) { if (f.severity == Severity::Error) ++e; else if (f.severity == Severity::Warning) ++w; }
        o << "| " << s.section << " | " << to_string(s.status) << (s.status_reason.empty() ? "" : " (" + s.status_reason + ")") << " | "
          << s.findings.total() << " | " << e << " | " << w << " | " << static_cast<std::uint64_t>(s.milliseconds) << " ms |\n";
    }
    o << "\n| Module | Files | Tested | Errors | Warnings | Health |\n|---|---:|---:|---:|---:|---|\n";
    for (const auto& m : r.modules)
        o << "| " << m.name << " | " << m.files << " | " << m.tested_files << " | " << m.errors << " | " << m.warnings << " | " << m.health << " |\n";
    return o.str();
}

inline std::string to_html(const Report& r) {
    std::ostringstream o;
    o << "<!DOCTYPE html><html lang=\"en\"><head><meta charset=\"utf-8\"><title>MTBStudioX source quality</title><style>"
         "body{font:14px system-ui,sans-serif;margin:24px;background:#0f1020;color:#e8e8f0}table{border-collapse:collapse;margin:12px 0}"
         "td,th{border:1px solid #33365a;padding:4px 8px;text-align:left;vertical-align:top}th{background:#1c1e3a}"
         ".error{color:#ff7a7a}.warning{color:#ffc65c}.advisory{color:#9ab8ff}.info{color:#aaa}code{color:#c9b6ff}</style></head><body>"
      << "<h1>MTBStudioX source quality</h1><p>" << html_escape(r.tool) << " " << html_escape(r.version) << " &middot; commit <code>"
      << html_escape(r.git_commit) << "</code> &middot; " << html_escape(r.generated_utc) << " &middot; " << r.files << " files</p>"
      << "<h2>Sections</h2><table><tr><th>Section</th><th>Status</th><th>Findings</th><th>Time</th></tr>";
    for (const auto& s : r.sections)
        o << "<tr><td>" << html_escape(s.section) << "</td><td>" << to_string(s.status) << " " << html_escape(s.status_reason) << "</td><td>"
          << s.findings.total() << "</td><td>" << static_cast<std::uint64_t>(s.milliseconds) << " ms</td></tr>";
    o << "</table><h2>Modules</h2><table><tr><th>Module</th><th>Files</th><th>Tested</th><th>Errors</th><th>Warnings</th><th>Health</th></tr>";
    for (const auto& m : r.modules)
        o << "<tr><td>" << html_escape(m.name) << "</td><td>" << m.files << "</td><td>" << m.tested_files << "</td><td>" << m.errors
          << "</td><td>" << m.warnings << "</td><td>" << m.health << "</td></tr>";
    o << "</table><h2>Findings</h2><table><tr><th>Severity</th><th>Rule</th><th>File</th><th>Message</th><th>Evidence</th></tr>";
    for (const auto& s : r.sections)
        for (const auto& f : s.findings.items())
            o << "<tr><td class=\"" << to_string(f.severity) << "\">" << to_string(f.severity) << "<br>" << to_string(f.confidence)
              << "</td><td>" << html_escape(f.rule) << "</td><td><code>" << html_escape(f.file) << ":" << f.line << "</code></td><td>"
              << html_escape(f.message) << "</td><td>" << html_escape(f.evidence) << "</td></tr>";
    o << "</table></body></html>\n";
    return o.str();
}

} // namespace mtb::audit::dashboard
