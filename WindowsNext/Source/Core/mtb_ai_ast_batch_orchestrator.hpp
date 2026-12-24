#pragma once
// MTBStudioX Pro — bounded batch coordinator for per-translation-unit AST frontends.
// C++17, header-only. The injected frontend owns Clang Tooling invocation and
// must populate the supplied SemanticIndex from the exact compile command.
#include "mtb_ai_compile_database.hpp"
#include "mtb_ai_semantic_index.hpp"
#include <algorithm>
#include <cstddef>
#include <string>
#include <utility>
#include <vector>

namespace mtb::ai::architecture {

enum class AstUnitState : unsigned char { Passed, Failed, Skipped };
struct AstUnitResult {
    std::string file;
    std::string configuration;
    AstUnitState state = AstUnitState::Skipped;
    std::size_t symbols_before = 0;
    std::size_t symbols_after = 0;
    std::size_t edges_before = 0;
    std::size_t edges_after = 0;
    std::string diagnostic;
};
struct AstBatchOptions {
    std::size_t max_units = 16384;
    std::size_t max_diagnostic_bytes = 4096;
    bool stop_on_first_failure = false;
};
struct AstBatchReport {
    std::size_t units_seen = 0;
    std::size_t units_run = 0;
    std::size_t units_passed = 0;
    std::size_t units_failed = 0;
    std::size_t units_skipped = 0;
    std::size_t symbols_added = 0;
    std::size_t edges_added = 0;
    bool complete_for_input = false;
    std::vector<AstUnitResult> units;
    std::vector<std::string> warnings;
};

class AstTranslationUnitFrontend {
public:
    virtual ~AstTranslationUnitFrontend() = default;
    // Implementations invoke Clang using this exact argv/configuration and
    // feed callbacks into index. Return false for parse/tool failure.
    virtual bool run(const CompileCommandInput& command,
                     const std::string& checkout_root,
                     SemanticIndex& index,
                     std::string& diagnostic) = 0;
};

class AstBatchOrchestrator {
    const CompileDatabase& database_;
    SemanticIndex& index_;
    AstTranslationUnitFrontend& frontend_;
    std::string checkout_root_;
    AstBatchOptions options_;

public:
    AstBatchOrchestrator(const CompileDatabase& database, SemanticIndex& index,
                         AstTranslationUnitFrontend& frontend,
                         std::string checkout_root, AstBatchOptions options = {})
        : database_(database), index_(index), frontend_(frontend),
          checkout_root_(std::move(checkout_root)), options_(options) {}

    AstBatchReport run() {
        AstBatchReport report;
        const auto& entries = database_.entries();
        report.units_seen = entries.size();
        if (database_.source_revision() != index_.source_revision() ||
            database_.source_revision().empty() || checkout_root_.empty() ||
            checkout_root_.size() > 2048) {
            report.warnings.push_back("Compile database, semantic index or checkout root identity is invalid.");
            report.units_skipped = entries.size();
            return report;
        }
        if (entries.size() > options_.max_units) {
            report.warnings.push_back("Translation-unit count exceeds configured batch limit; no units were run.");
            report.units_skipped = entries.size();
            return report;
        }
        if (entries.empty()) {
            report.warnings.push_back("No translation units were supplied.");
            return report;
        }

        const auto initial_symbols = index_.symbols().size();
        const auto initial_edges = index_.edges().size();

        for (const auto& command : entries) {
            AstUnitResult unit;
            unit.file = command.file;
            unit.configuration = command.configuration;
            unit.symbols_before = index_.symbols().size();
            unit.edges_before = index_.edges().size();

            if (command.source_revision != index_.source_revision()) {
                unit.state = AstUnitState::Skipped;
                unit.diagnostic = "Source revision mismatch; unit skipped.";
                ++report.units_skipped;
            } else {
                std::string diagnostic;
                ++report.units_run;
                const bool ok = frontend_.run(command, checkout_root_, index_, diagnostic);
                unit.symbols_after = index_.symbols().size();
                unit.edges_after = index_.edges().size();
                if (ok) {
                    unit.state = AstUnitState::Passed;
                    ++report.units_passed;
                } else {
                    unit.state = AstUnitState::Failed;
                    ++report.units_failed;
                    if (diagnostic.size() > options_.max_diagnostic_bytes)
                        diagnostic.resize(options_.max_diagnostic_bytes);
                    unit.diagnostic = std::move(diagnostic);
                }
            }
            if (unit.symbols_after == 0) unit.symbols_after = index_.symbols().size();
            if (unit.edges_after == 0) unit.edges_after = index_.edges().size();
            report.units.push_back(std::move(unit));
            if (options_.stop_on_first_failure && report.units.back().state == AstUnitState::Failed) {
                report.units_skipped += entries.size() - report.units.size();
                break;
            }
        }

        report.symbols_added = index_.symbols().size() - initial_symbols;
        report.edges_added = index_.edges().size() - initial_edges;
        report.complete_for_input = report.units_run == entries.size() &&
            report.units_passed == entries.size() && report.units_failed == 0 &&
            report.units_skipped == 0;
        if (!report.complete_for_input)
            report.warnings.push_back("AST batch is partial or failed; do not treat its index as complete.");
        report.warnings.push_back("Coverage is only for supplied compile commands/configurations and frontend-reported AST records.");
        return report;
    }
};

} // namespace mtb::ai::architecture
