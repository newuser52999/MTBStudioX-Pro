#pragma once
// MTBStudioX Pro — deterministic defect intake, deduplication and prioritization.
// C++17, header-only. Findings are evidence records, not claims that a defect
// has been proven. This module does not scan files or execute analyzers itself.
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace mtb::ai::diagnostics {

enum class Severity : std::uint8_t { Info, Low, Medium, High, Critical };
enum class Confidence : std::uint8_t { Hypothesis, Corroborated, Reproduced };
enum class FindingState : std::uint8_t { Open, Triaged, Accepted, Rejected, Resolved };

struct DefectFinding {
    std::string finding_id;
    std::string fingerprint;
    std::string module;
    std::string file;
    std::size_t line = 0;
    std::string category;
    std::string summary;
    std::string evidence;
    std::string source_revision;
    Severity severity = Severity::Medium;
    Confidence confidence = Confidence::Hypothesis;
    FindingState state = FindingState::Open;
    std::uint32_t occurrences = 1;
};

struct TriageResult {
    bool accepted = false;
    bool duplicate = false;
    std::size_t index = 0;
    std::string reason;
};

class DefectTriage {
    static constexpr std::size_t kMaxFindings = 16384;
    std::vector<DefectFinding> findings_;

    static bool valid(const DefectFinding& f) {
        return !f.finding_id.empty() && f.finding_id.size() <= 128 &&
            !f.fingerprint.empty() && f.fingerprint.size() <= 256 &&
            !f.module.empty() && f.module.size() <= 128 &&
            !f.file.empty() && f.file.size() <= 512 &&
            f.line <= 100000000u &&
            !f.category.empty() && f.category.size() <= 96 &&
            !f.summary.empty() && f.summary.size() <= 1024 &&
            f.evidence.size() <= 4096 &&
            !f.source_revision.empty() && f.source_revision.size() <= 128 &&
            static_cast<unsigned>(f.severity) <= static_cast<unsigned>(Severity::Critical) &&
            static_cast<unsigned>(f.confidence) <= static_cast<unsigned>(Confidence::Reproduced) &&
            static_cast<unsigned>(f.state) <= static_cast<unsigned>(FindingState::Resolved) &&
            f.occurrences > 0;
    }

    static unsigned score(const DefectFinding& f) {
        // Explicit, explainable priority score. Severity dominates; confidence
        // raises actionable reproducible findings without hiding uncertainty.
        static constexpr unsigned severity[] = {0, 10, 25, 55, 100};
        static constexpr unsigned confidence[] = {0, 8, 18};
        const unsigned repeat = std::min<unsigned>(f.occurrences, 10u) - 1u;
        return severity[static_cast<unsigned>(f.severity)] +
               confidence[static_cast<unsigned>(f.confidence)] + repeat * 2u;
    }

public:
    const std::vector<DefectFinding>& findings() const noexcept { return findings_; }
    std::size_t size() const noexcept { return findings_.size(); }

    TriageResult ingest(const DefectFinding& f) {
        if (!valid(f)) return {false, false, 0, "Invalid or out-of-bounds finding."};
        const auto it = std::find_if(findings_.begin(), findings_.end(),
            [&](const DefectFinding& old) {
                return old.fingerprint == f.fingerprint &&
                       old.source_revision == f.source_revision;
            });
        if (it != findings_.end()) {
            if (it->occurrences < 1000000u) ++it->occurrences;
            if (static_cast<unsigned>(f.severity) > static_cast<unsigned>(it->severity))
                it->severity = f.severity;
            if (static_cast<unsigned>(f.confidence) > static_cast<unsigned>(it->confidence))
                it->confidence = f.confidence;
            const auto index = static_cast<std::size_t>(it - findings_.begin());
            return {true, true, index, "Duplicate fingerprint merged for same source revision."};
        }
        if (findings_.size() >= kMaxFindings)
            return {false, false, 0, "Finding capacity reached."};
        findings_.push_back(f);
        return {true, false, findings_.size() - 1, "New finding accepted."};
    }

    bool set_state(const std::string& finding_id, FindingState state) {
        if (static_cast<unsigned>(state) > static_cast<unsigned>(FindingState::Resolved))
            return false;
        const auto it = std::find_if(findings_.begin(), findings_.end(),
            [&](const DefectFinding& f) { return f.finding_id == finding_id; });
        if (it == findings_.end()) return false;
        it->state = state;
        return true;
    }

    std::vector<std::size_t> prioritized_open() const {
        std::vector<std::size_t> order;
        for (std::size_t i = 0; i < findings_.size(); ++i)
            if (findings_[i].state == FindingState::Open ||
                findings_[i].state == FindingState::Triaged)
                order.push_back(i);
        std::stable_sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) {
            const unsigned sa = score(findings_[a]);
            const unsigned sb = score(findings_[b]);
            if (sa != sb) return sa > sb;
            if (findings_[a].module != findings_[b].module)
                return findings_[a].module < findings_[b].module;
            return findings_[a].finding_id < findings_[b].finding_id;
        });
        return order;
    }

    static unsigned priority_score(const DefectFinding& f) { return score(f); }
};

} // namespace mtb::ai::diagnostics
