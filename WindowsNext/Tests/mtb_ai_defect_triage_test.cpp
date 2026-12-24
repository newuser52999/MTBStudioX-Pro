#include "../Source/Core/mtb_ai_defect_triage.hpp"
#include <limits>

int main() {
    using namespace mtb::ai::diagnostics;
    DefectTriage triage;
    auto make = [](const char* id, const char* fingerprint, const char* revision,
                   Severity severity, Confidence confidence) {
        DefectFinding f;
        f.finding_id = id;
        f.fingerprint = fingerprint;
        f.module = "MTBX";
        f.file = "WindowsNext/Source/Core/physics_step.hpp";
        f.line = 42;
        f.category = "bounds";
        f.summary = "Potential out-of-range body index.";
        f.evidence = "Static analyzer warning; requires reproduction.";
        f.source_revision = revision;
        f.severity = severity;
        f.confidence = confidence;
        return f;
    };

    auto a = triage.ingest(make("f-1", "fp-1", "rev-a", Severity::Medium,
                                Confidence::Hypothesis));
    if (!a.accepted || a.duplicate || triage.size() != 1) return 1;

    auto duplicate = triage.ingest(make("f-2", "fp-1", "rev-a", Severity::High,
                                        Confidence::Reproduced));
    if (!duplicate.accepted || !duplicate.duplicate || triage.size() != 1) return 2;
    const auto& merged = triage.findings()[0];
    if (merged.occurrences != 2 || merged.severity != Severity::High ||
        merged.confidence != Confidence::Reproduced) return 3;

    auto changed_revision = triage.ingest(make("f-3", "fp-1", "rev-b",
                                               Severity::Low, Confidence::Hypothesis));
    if (!changed_revision.accepted || changed_revision.duplicate || triage.size() != 2) return 4;

    auto critical = make("f-4", "fp-4", "rev-a", Severity::Critical,
                         Confidence::Corroborated);
    critical.module = "HybridAI";
    if (!triage.ingest(critical).accepted) return 5;

    const auto order = triage.prioritized_open();
    if (order.size() != 3 || triage.findings()[order[0]].finding_id != "f-4") return 6;

    if (!triage.set_state("f-4", FindingState::Resolved)) return 7;
    if (triage.prioritized_open().size() != 2) return 8;
    if (triage.set_state("missing", FindingState::Resolved)) return 9;

    auto invalid = make("bad", "fp-bad", "rev-a", Severity::Critical,
                        Confidence::Reproduced);
    invalid.summary.clear();
    if (triage.ingest(invalid).accepted) return 10;
    invalid = make("bad2", "fp-bad2", "rev-a", Severity::Critical,
                   Confidence::Reproduced);
    invalid.occurrences = 0;
    if (triage.ingest(invalid).accepted) return 11;

    // Same source revision is deduplicated; a later revision remains auditable.
    if (DefectTriage::priority_score(triage.findings()[0]) == 0) return 12;
    return 0;
}
