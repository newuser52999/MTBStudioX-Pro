#include "../Source/Core/mtb_ai_diagnostic_adapter.hpp"

int main() {
    using namespace mtb::ai::diagnostics;
    DefectTriage triage;
    NormalizedDiagnostic d;
    d.tool = DiagnosticTool::ClangTidy;
    d.severity = ToolSeverity::Warning;
    d.diagnostic_code = "bugprone-narrowing-conversions";
    d.message = "Potential narrowing conversion.";
    d.module = "MTBX";
    d.file = "WindowsNext/Source/Core/physics_step.hpp";
    d.line = 117;
    d.source_revision = "rev-001";
    d.analyzer_version = "clang-tidy-20";
    d.run_id = "run-001";

    auto a = ingest_diagnostic(triage, d);
    if (!a.accepted || a.duplicate || triage.size() != 1) return 1;
    if (triage.findings()[0].severity != Severity::Medium ||
        triage.findings()[0].confidence != Confidence::Corroborated) return 2;

    d.run_id = "run-002";
    d.message = "Different wording for the same diagnostic.";
    auto b = ingest_diagnostic(triage, d);
    if (!b.accepted || !b.duplicate || triage.size() != 1 ||
        triage.findings()[0].occurrences != 2) return 3;

    d.source_revision = "rev-002";
    auto c = ingest_diagnostic(triage, d);
    if (!c.accepted || c.duplicate || triage.size() != 2) return 4;

    d.severity = ToolSeverity::Fatal;
    d.reproduced = true;
    d.source_revision = "rev-003";
    auto e = ingest_diagnostic(triage, d);
    if (!e.accepted || triage.findings()[2].severity != Severity::Critical ||
        triage.findings()[2].confidence != Confidence::Reproduced) return 5;

    d.message.clear();
    if (ingest_diagnostic(triage, d).accepted) return 6;
    d.message = "valid";
    d.tool = static_cast<DiagnosticTool>(255);
    if (ingest_diagnostic(triage, d).accepted) return 7;
    d.tool = DiagnosticTool::Gcc;
    d.severity = static_cast<ToolSeverity>(255);
    if (ingest_diagnostic(triage, d).accepted) return 8;

    const auto x = diagnostic_fingerprint(d);
    d.message = "A changed message does not alter identity.";
    if (diagnostic_fingerprint(d) != x) return 9;
    d.line++;
    if (diagnostic_fingerprint(d) == x) return 10;
    return 0;
}
