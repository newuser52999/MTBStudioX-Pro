#pragma once
// MTBStudioX Pro — connects validated build results to defect triage and
// evidence-backed learning. It consumes normalized diagnostics supplied by
// a trusted parser/runner; it does not parse arbitrary logs or auto-promote
// source changes. C++17, header-only.
#include "mtb_ai_build_plan.hpp"
#include "mtb_ai_diagnostic_adapter.hpp"
#include "mtb_ai_evidence.hpp"
#include <algorithm>
#include <cstddef>
#include <string>
#include <vector>

namespace mtb::ai::build {

struct BuildFeedbackReport {
    bool result_valid = false;
    bool evidence_recorded = false;
    std::size_t diagnostics_accepted = 0;
    std::size_t diagnostics_rejected = 0;
    std::size_t duplicate_diagnostics = 0;
    std::string reason;
};

class BuildFeedbackLoop {
    const BuildPlan& plan_;
    diagnostics::DefectTriage& triage_;
    ::mtb::ai::EvidenceGatedIntelligence& intelligence_;

    static const char* stage_name(Stage stage) {
        switch (stage) {
        case Stage::Configure: return "cmake-configure";
        case Stage::Compile: return "compile";
        case Stage::Test: return "regression-test";
        case Stage::StaticAnalysis: return "static-analysis";
        }
        return "unknown-stage";
    }

public:
    BuildFeedbackLoop(const BuildPlan& plan,
                      diagnostics::DefectTriage& triage,
                      ::mtb::ai::EvidenceGatedIntelligence& intelligence)
        : plan_(plan), triage_(triage), intelligence_(intelligence) {}

    BuildFeedbackReport record(const BuildJob& job,
                               const JobResult& result,
                               const std::vector<diagnostics::NormalizedDiagnostic>& normalized,
                               ::mtb::ai::StudioDomain studio,
                               const std::string& run_id,
                               std::uint64_t recorded_tick) {
        BuildFeedbackReport report;
        if (run_id.empty() || run_id.size() > 128 ||
            static_cast<unsigned>(studio) > static_cast<unsigned>(::mtb::ai::StudioDomain::Simulation)) {
            report.reason = "Invalid run ID or studio domain.";
            return report;
        }
        std::string validation_reason;
        if (job.job_id != result.job_id ||
            job.source_revision != result.source_revision ||
            !plan_.validate_result(result, &validation_reason)) {
            report.reason = validation_reason.empty()
                ? "Job/result identity mismatch." : validation_reason;
            return report;
        }
        report.result_valid = true;

        for (const auto& diagnostic : normalized) {
            // Never silently associate diagnostics from a different build.
            if (diagnostic.source_revision != job.source_revision ||
                diagnostic.run_id != run_id) {
                ++report.diagnostics_rejected;
                continue;
            }
            const auto ingested = diagnostics::ingest_diagnostic(triage_, diagnostic);
            if (!ingested.accepted) {
                ++report.diagnostics_rejected;
                continue;
            }
            ++report.diagnostics_accepted;
            if (ingested.duplicate) ++report.duplicate_diagnostics;
        }

        ::mtb::ai::StrategyEvidence evidence;
        evidence.evidence_id = "build:" + run_id + ":" + job.job_id;
        evidence.strategy_id = "build-pipeline:" + job.executable + ":" + stage_name(job.stage);
        evidence.studio = studio;
        evidence.kind = job.stage == Stage::StaticAnalysis
            ? ::mtb::ai::EvidenceKind::StaticAnalysis
            : (job.stage == Stage::Test ? ::mtb::ai::EvidenceKind::IntegrationTest
                                        : ::mtb::ai::EvidenceKind::UnitTest);
        evidence.outcome = result.state == JobState::Passed
            ? ::mtb::ai::EvidenceOutcome::Passed
            : (result.state == JobState::Failed || result.state == JobState::TimedOut
                ? ::mtb::ai::EvidenceOutcome::Failed : ::mtb::ai::EvidenceOutcome::Partial);
        evidence.run_id = run_id;
        evidence.suite = stage_name(job.stage);
        evidence.source_revision = job.source_revision;
        evidence.artifact_hash = result.artifact_hash;
        evidence.provenance = "BuildFeedbackLoop; job=" + job.job_id +
            "; executable=" + job.executable;
        evidence.note = result.log_excerpt.substr(0, 512);
        evidence.quality_score = result.state == JobState::Passed ? 1.0 :
            (result.state == JobState::Failed || result.state == JobState::TimedOut ? 0.0 : 0.25);
        evidence.recorded_tick = recorded_tick;
        report.evidence_recorded = intelligence_.record_evidence(evidence);
        if (!report.evidence_recorded)
            report.reason = "Build result validated, but evidence was rejected or duplicated.";
        return report;
    }
};

} // namespace mtb::ai::build
