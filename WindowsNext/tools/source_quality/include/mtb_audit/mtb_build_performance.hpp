#pragma once
// Section 8: build performance.
//
// Uses the real build, not an estimate: the task graph comes from Ninja's
// build.ninja (every "build" statement with its explicit, implicit and
// order-only inputs) and task times from .ninja_log. Reports:
//   build.critical_path   the chain of tasks that set the minimum build time
//   build.slow_task       the slowest compile and link steps
//   build.regression      tasks slower than in a baseline log by > threshold
// Baselines are matched by output path within one build folder, so only
// like-for-like configurations are compared. MSBuild (the Visual Studio
// generator) has no equivalent log; for it this section reports "not run".
#include "mtb_audit_common.hpp"

#include <map>
#include <unordered_map>

namespace mtb::audit::build_perf {

struct LogEntry { std::uint64_t start_ms = 0, end_ms = 0; std::string output; };

// .ninja_log v5/v6: "start\tend\tmtime\toutput\thash". Later lines win.
inline bool parse_log(std::istream& in, std::vector<LogEntry>& out, std::string& error) {
    std::string line;
    if (!std::getline(in, line) || !line.starts_with("# ninja log v")) { error = "not a .ninja_log"; return false; }
    std::unordered_map<std::string, std::size_t> last;
    while (std::getline(in, line)) {
        if (line.empty() || line[0] == '#') continue;
        std::vector<std::string_view> f;
        std::string_view s(line);
        while (true) { const auto tab = s.find('\t'); f.push_back(s.substr(0, tab)); if (tab == std::string_view::npos) break; s.remove_prefix(tab + 1); }
        if (f.size() < 4) continue;
        LogEntry e;
        auto num = [](std::string_view v, std::uint64_t& n) {
            n = 0;
            if (v.empty()) return false;
            for (char c : v) { if (c < '0' || c > '9') return false; if (!checked_mul(n, 10, n) || !checked_add(n, static_cast<std::uint64_t>(c - '0'), n)) return false; }
            return true;
        };
        if (!num(f[0], e.start_ms) || !num(f[1], e.end_ms) || e.end_ms < e.start_ms) continue;
        e.output = std::string(f[3]);
        const auto it = last.find(e.output);
        if (it != last.end()) out[it->second] = std::move(e);
        else { last.emplace(e.output, out.size()); out.push_back(std::move(e)); }
    }
    return true;
}

struct Task { std::vector<std::string> outputs; std::vector<std::string> inputs; std::string rule; };

// build.ninja: "build outs [| implicit outs]: rule ins [| implicit] [|| order-only]".
// Handles $-escapes ("$ ", "$:", "$$") and "$"-newline continuations, and
// follows "include" and "subninja" files relative to the build folder.
inline bool parse_build_ninja(const std::filesystem::path& file, const std::filesystem::path& build_dir,
                              std::vector<Task>& tasks, std::string& error, int depth = 0) {
    if (depth > 16) { error = "include depth"; return false; }
    std::ifstream in(file, std::ios::binary);
    if (!in) { error = "cannot open " + generic_utf8(file); return false; }
    std::string logical, line;
    auto words = [](std::string_view s) {
        std::vector<std::string> w;
        std::string cur;
        for (std::size_t i = 0; i < s.size(); ++i) {
            const char c = s[i];
            if (c == '$' && i + 1 < s.size()) {
                const char n = s[i + 1];
                if (n == ' ' || n == ':' || n == '$') { cur.push_back(n); ++i; continue; }
                cur.push_back(c); continue;
            }
            if (c == ' ') { if (!cur.empty()) { w.push_back(cur); cur.clear(); } continue; }
            if (c == ':' ) { if (!cur.empty()) { w.push_back(cur); cur.clear(); } w.push_back(":"); continue; }
            cur.push_back(c);
        }
        if (!cur.empty()) w.push_back(cur);
        return w;
    };
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        // Continuation: an unescaped '$' at the end of the line.
        std::size_t dollars = 0;
        for (auto r = line.rbegin(); r != line.rend() && *r == '$'; ++r) ++dollars;
        if (dollars % 2 == 1) { line.pop_back(); logical += line; continue; }
        logical += line;
        std::string_view s(logical);
        if (s.starts_with("build ")) {
            const auto w = words(s.substr(6));
            Task t;
            std::size_t i = 0;
            bool implicit_out = false;
            for (; i < w.size() && w[i] != ":"; ++i) { if (w[i] == "|") { implicit_out = true; continue; } t.outputs.push_back(w[i]); }
            (void)implicit_out;
            if (i < w.size()) ++i;
            if (i < w.size()) t.rule = w[i++];
            for (; i < w.size(); ++i) if (w[i] != "|" && w[i] != "||" && w[i] != "|@") t.inputs.push_back(w[i]);
            if (t.rule != "phony") tasks.push_back(std::move(t));
        } else if (s.starts_with("include ") || s.starts_with("subninja ")) {
            const auto w = words(s.substr(s.find(' ') + 1));
            if (!w.empty() && !parse_build_ninja(build_dir / w[0], build_dir, tasks, error, depth + 1)) return false;
        }
        logical.clear();
    }
    return true;
}

struct Options {
    std::filesystem::path build_dir;              // folder with build.ninja and .ninja_log
    std::filesystem::path baseline_log;           // optional earlier .ninja_log of the same folder
    double regression_ratio = 1.25;               // slower by 25 %...
    std::uint64_t regression_min_ms = 500;        // ...and by at least half a second
    std::size_t report_top = 15;
};

struct Analysis {
    std::uint64_t tasks = 0, timed = 0;
    std::uint64_t total_ms = 0;                   // sum of task times (CPU-ish)
    std::uint64_t wall_ms = 0;                    // first start to last end
    std::uint64_t critical_ms = 0;
    std::vector<std::string> critical_path;       // outputs, first to last
    std::vector<LogEntry> slowest;
};

inline bool analyze(const std::vector<Task>& tasks, const std::vector<LogEntry>& log, std::size_t top, Analysis& a) {
    std::unordered_map<std::string, std::uint64_t> duration;
    std::uint64_t first = std::numeric_limits<std::uint64_t>::max(), last = 0;
    Counter total;
    for (const auto& e : log) {
        duration[e.output] = e.end_ms - e.start_ms;
        total.add(e.end_ms - e.start_ms);
        first = std::min(first, e.start_ms);
        last = std::max(last, e.end_ms);
    }
    a.total_ms = total.value;
    a.wall_ms = log.empty() ? 0 : last - first;
    a.tasks = tasks.size();
    // Producer of each output.
    std::unordered_map<std::string, std::uint32_t> producer;
    for (std::uint32_t i = 0; i < tasks.size(); ++i) for (const auto& o : tasks[i].outputs) producer.emplace(o, i);
    // Longest path over the DAG, memoized, iterative (deep link chains).
    const auto n = tasks.size();
    std::vector<std::uint64_t> best(n, 0);
    std::vector<std::int64_t> next(n, -1);
    std::vector<std::uint8_t> state(n, 0);   // 0 new, 1 on stack, 2 done
    std::vector<std::uint64_t> own(n, 0);
    for (std::uint32_t i = 0; i < n; ++i) {
        for (const auto& o : tasks[i].outputs) { const auto d = duration.find(o); if (d != duration.end()) { own[i] = std::max(own[i], d->second); } }
        if (own[i]) ++a.timed;
    }
    for (std::uint32_t root = 0; root < n; ++root) {
        if (state[root] == 2) continue;
        std::vector<std::pair<std::uint32_t, std::size_t>> stack{{root, 0}};
        state[root] = 1;
        while (!stack.empty()) {
            auto& [v, k] = stack.back();
            const auto& ins = tasks[v].inputs;
            if (k < ins.size()) {
                const auto p = producer.find(ins[k++]);
                if (p == producer.end()) continue;
                const auto w = p->second;
                if (state[w] == 1) return false;   // cycle: not a valid build graph
                if (state[w] == 0) { state[w] = 1; stack.push_back({w, 0}); }
                continue;
            }
            std::uint64_t longest = 0;
            std::int64_t via = -1;
            for (const auto& in : ins) {
                const auto p = producer.find(in);
                if (p != producer.end() && best[p->second] > longest) { longest = best[p->second]; via = p->second; }
            }
            if (!checked_add(longest, own[v], best[v])) best[v] = std::numeric_limits<std::uint64_t>::max();
            next[v] = via;
            state[v] = 2;
            stack.pop_back();
        }
    }
    std::uint32_t end = 0;
    for (std::uint32_t i = 0; i < n; ++i) if (best[i] > best[end]) end = i;
    if (n) {
        a.critical_ms = best[end];
        for (std::int64_t v = end; v >= 0; v = next[static_cast<std::size_t>(v)])
            a.critical_path.push_back(tasks[static_cast<std::size_t>(v)].outputs.empty() ? "?" : tasks[static_cast<std::size_t>(v)].outputs.front());
        std::reverse(a.critical_path.begin(), a.critical_path.end());
    }
    a.slowest = log;
    std::sort(a.slowest.begin(), a.slowest.end(), [](const LogEntry& x, const LogEntry& y) { return x.end_ms - x.start_ms > y.end_ms - y.start_ms; });
    if (a.slowest.size() > top) a.slowest.resize(top);
    return true;
}

inline SectionResult run(const Options& opt) {
    SectionResult out;
    out.section = "build";
    if (opt.build_dir.empty() || !std::filesystem::exists(opt.build_dir / ".ninja_log") || !std::filesystem::exists(opt.build_dir / "build.ninja")) {
        out.status = RunStatus::NotRun;
        out.status_reason = "no Ninja build folder given (MSBuild keeps no task log)";
        return out;
    }
    std::vector<Task> tasks;
    std::vector<LogEntry> log;
    std::string error;
    std::ifstream lf(opt.build_dir / ".ninja_log");
    if (!parse_log(lf, log, error) || !parse_build_ninja(opt.build_dir / "build.ninja", opt.build_dir, tasks, error)) {
        out.status = RunStatus::Failed;
        out.status_reason = error;
        return out;
    }
    Analysis a;
    if (!analyze(tasks, log, opt.report_top, a)) {
        out.status = RunStatus::Failed;
        out.status_reason = "build.ninja contains a dependency cycle";
        return out;
    }
    std::string chain;
    for (const auto& c : a.critical_path) if (chain.size() < 600) chain += (chain.empty() ? "" : " -> ") + c;
    out.findings.add({"build", "build.critical_path", Severity::Info, Confidence::Verified, generic_utf8(opt.build_dir / "build.ninja"), 0,
                      "Critical path " + std::to_string(a.critical_ms) + " ms over " + std::to_string(a.critical_path.size()) +
                          " tasks; wall time " + std::to_string(a.wall_ms) + " ms", chain});
    for (const auto& e : a.slowest)
        out.findings.add({"build", "build.slow_task", Severity::Info, Confidence::Verified, e.output, 0,
                          std::to_string(e.end_ms - e.start_ms) + " ms", {}});
    if (!opt.baseline_log.empty()) {
        std::ifstream bf(opt.baseline_log);
        std::vector<LogEntry> base;
        std::string berr;
        if (parse_log(bf, base, berr)) {
            std::unordered_map<std::string, std::uint64_t> before;
            for (const auto& e : base) before[e.output] = e.end_ms - e.start_ms;
            for (const auto& e : log) {
                const auto b = before.find(e.output);
                if (b == before.end() || b->second == 0) continue;
                const auto now = e.end_ms - e.start_ms;
                if (static_cast<double>(now) > static_cast<double>(b->second) * opt.regression_ratio && now - b->second >= opt.regression_min_ms)
                    out.findings.add({"build", "build.regression", Severity::Warning, Confidence::Verified, e.output, 0,
                                      std::to_string(b->second) + " ms -> " + std::to_string(now) + " ms", {}});
            }
        } else {
            out.status_reason = "baseline: " + berr;
        }
    }
    out.metric("tasks", a.tasks);
    out.metric("timed_tasks", a.timed);
    out.metric("sum_of_task_ms", a.total_ms);
    out.metric("wall_ms", a.wall_ms);
    out.metric("critical_path_ms", a.critical_ms);
    out.status = a.timed < a.tasks ? RunStatus::Partial : RunStatus::Complete;
    if (a.timed < a.tasks && out.status_reason.empty()) out.status_reason = "some tasks have no time in .ninja_log (not built yet or up to date)";
    return out;
}

} // namespace mtb::audit::build_perf
