// mtb_source_audit — runs the MTBStudioX Pro Source Quality System on a tree.
// Claude's verified version (2026-12-18). Read only: it never changes, moves
// or deletes a source file or asset. Development tool; not shipped.
//
//   mtb_source_audit --root WindowsNext --out audit-report
//                    [--include-dir Source/Core]... [--reference CMakeLists.txt]...
//                    [--asset-root DIR] [--build-dir build] [--baseline-log FILE]
//                    [--commit SHA] [--budget-seconds 600] [--no-assets]
//                    [--fail-on error|warning]
// Writes report.json, report.csv, report.html and report.md into --out.
// Exit code: 0 ran (and no finding at the --fail-on level), 1 findings at
// that level, 2 usage or I/O error.
#include "mtb_audit/mtb_audit_system.hpp"

#include <cstdio>
#include <iostream>

namespace {
int usage(const char* why) {
    std::fprintf(stderr, "mtb_source_audit: %s\nSee the comment at the top of mtb_source_audit.cpp for options.\n", why);
    return 2;
}
bool write(const std::filesystem::path& p, const std::string& text) {
    std::ofstream o(p, std::ios::binary | std::ios::trunc);
    o << text;
    return static_cast<bool>(o);
}
} // namespace

int main(int argc, char** argv) {
    using namespace mtb::audit;
    dashboard::Config cfg;
    std::filesystem::path out_dir = "audit-report";
    bool custom_includes = false;
    int fail_level = -1;
    for (int i = 1; i < argc; ++i) {
        const std::string_view a = argv[i];
        auto value = [&]() -> const char* { return i + 1 < argc ? argv[++i] : nullptr; };
        const char* v = nullptr;
        if (a == "--root" && (v = value())) cfg.root = v;
        else if (a == "--out" && (v = value())) out_dir = v;
        else if (a == "--include-dir" && (v = value())) { if (!custom_includes) cfg.include_dirs.clear(); custom_includes = true; cfg.include_dirs.push_back(v); }
        else if (a == "--reference" && (v = value())) cfg.reference_files.emplace_back(v);
        else if (a == "--asset-root" && (v = value())) cfg.asset_root = v;
        else if (a == "--build-dir" && (v = value())) cfg.build.build_dir = v;
        else if (a == "--baseline-log" && (v = value())) cfg.build.baseline_log = v;
        else if (a == "--commit" && (v = value())) cfg.git_commit = v;
        else if (a == "--budget-seconds" && (v = value())) cfg.budget = std::chrono::seconds(std::max(1, std::atoi(v)));
        else if (a == "--no-assets") cfg.run_assets = false;
        else if (a == "--fail-on" && (v = value())) fail_level = std::string_view(v) == "warning" ? 2 : 3;
        else return usage(("unknown or incomplete option: " + std::string(a)).c_str());
    }
    if (cfg.root.empty()) return usage("--root is required");
    std::error_code ec;
    if (!std::filesystem::is_directory(cfg.root, ec)) return usage("--root is not a folder");
    std::filesystem::create_directories(out_dir, ec);
    if (ec) return usage("cannot create --out folder");

    const auto report = dashboard::run(cfg);
    if (!write(out_dir / "report.json", dashboard::to_json(report)) || !write(out_dir / "report.csv", dashboard::to_csv(report)) ||
        !write(out_dir / "report.html", dashboard::to_html(report)) || !write(out_dir / "report.md", dashboard::to_markdown(report)))
        return usage("cannot write the report files");
    std::cout << dashboard::to_markdown(report);
    if (fail_level >= 0)
        for (const auto& s : report.sections)
            for (const auto& f : s.findings.items())
                if (static_cast<int>(f.severity) >= fail_level) return 1;
    return 0;
}
