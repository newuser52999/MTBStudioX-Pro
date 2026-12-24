#pragma once
// Converts normalized compiler/static-analyzer diagnostics into the bounded
// defect triage ledger. This is an adapter contract, not a raw log parser.
#include "mtb_ai_defect_triage.hpp"
#include <cstddef>
#include <cstdint>
#include <string>

namespace mtb::ai::diagnostics {

enum class DiagnosticTool : std::uint8_t { Msvc, Clang, Gcc, ClangTidy, Cppcheck, Sanitizer, Internal };
enum class ToolSeverity : std::uint8_t { Note, Warning, Error, Fatal };

struct NormalizedDiagnostic {
    DiagnosticTool tool = DiagnosticTool::Internal;
    ToolSeverity severity = ToolSeverity::Warning;
    std::string diagnostic_code;
    std::string message;
    std::string module;
    std::string file;
    std::size_t line = 0;
    std::string source_revision;
    std::string analyzer_version;
    std::string run_id;
    bool reproduced = false;
};

struct AdapterResult {
    bool accepted = false;
    bool duplicate = false;
    std::size_t finding_index = 0;
    std::string reason;
};

inline std::uint64_t diagnostic_fingerprint(const NormalizedDiagnostic& d) {
    // FNV-1a 64 over stable diagnostic identity fields. Message text is
    // intentionally excluded so compiler wording changes do not split records.
    std::uint64_t hash = UINT64_C(14695981039346656037);
    const auto add = [&](const std::string& value) {
        for (const unsigned char c : value) {
            hash ^= static_cast<std::uint64_t>(c);
            hash *= UINT64_C(1099511628211);
        }
        hash ^= UINT64_C(0xff);
        hash *= UINT64_C(1099511628211);
    };
    add(std::to_string(static_cast<unsigned>(d.tool)));
    add(d.diagnostic_code);
    add(d.module);
    add(d.file);
    add(std::to_string(d.line));
    return hash;
}

inline AdapterResult ingest_diagnostic(DefectTriage& triage,
                                       const NormalizedDiagnostic& d) {
    if (static_cast<unsigned>(d.tool) > static_cast<unsigned>(DiagnosticTool::Internal) ||
        static_cast<unsigned>(d.severity) > static_cast<unsigned>(ToolSeverity::Fatal) ||
        d.diagnostic_code.size() > 96 || d.message.empty() || d.message.size() > 1024 ||
        d.module.empty() || d.file.empty() || d.source_revision.empty() ||
        d.analyzer_version.empty() || d.run_id.empty() ||
        d.analyzer_version.size() > 128 || d.run_id.size() > 128) {
        return {false, false, 0, "Malformed normalized diagnostic."};
    }

    DefectFinding finding;
    const auto fingerprint = diagnostic_fingerprint(d);
    finding.fingerprint = "diag-" + std::to_string(fingerprint);
    finding.finding_id = finding.fingerprint + "-" + d.source_revision;
    finding.module = d.module;
    finding.file = d.file;
    finding.line = d.line;
    finding.category = d.diagnostic_code.empty() ? "tool-diagnostic" : d.diagnostic_code;
    finding.summary = d.message;
    finding.evidence = "tool=" + std::to_string(static_cast<unsigned>(d.tool)) +
        "; version=" + d.analyzer_version + "; run=" + d.run_id;
    finding.source_revision = d.source_revision;
    finding.severity = d.severity == ToolSeverity::Fatal ? Severity::Critical :
        (d.severity == ToolSeverity::Error ? Severity::High :
         (d.severity == ToolSeverity::Warning ? Severity::Medium : Severity::Info));
    finding.confidence = d.reproduced ? Confidence::Reproduced : Confidence::Corroborated;

    const auto result = triage.ingest(finding);
    return {result.accepted, result.duplicate, result.index, result.reason};
}

} // namespace mtb::ai::diagnostics
