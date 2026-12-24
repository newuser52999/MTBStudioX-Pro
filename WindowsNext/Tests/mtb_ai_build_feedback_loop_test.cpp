#include "../Source/Core/mtb_ai_build_feedback_loop.hpp"

int main() {
    using namespace mtb::ai::build;
    using namespace mtb::ai::diagnostics;
    BuildPlan plan;
    BuildJob job;
    job.job_id = "compile-core";
    job.tool = Tool::CMake;
    job.stage = Stage::Compile;
    job.executable = "cmake";
    job.arguments = {"--build", "build"};
    job.working_directory = "WindowsNext";
    job.source_revision = "rev-42";
    job.timeout_seconds = 600;
    job.max_log_bytes = 65536;
    if (!plan.add(job)) return 1;

    DefectTriage triage;
    mtb::ai::EvidenceGatedIntelligence intelligence;
    BuildFeedbackLoop feedback(plan, triage, intelligence);

    JobResult result;
    result.job_id = job.job_id;
    result.state = JobState::Failed;
    result.exit_code = 2;
    result.source_revision = job.source_revision;
    result.log_excerpt = "compile failed";
    result.artifact_hash = "log-hash-001";

    NormalizedDiagnostic diagnostic;
    diagnostic.tool = DiagnosticTool::Msvc;
    diagnostic.severity = ToolSeverity::Error;
    diagnostic.diagnostic_code = "C2672";
    diagnostic.message = "No matching overloaded function.";
    diagnostic.module = "HybridAI";
    diagnostic.file = "WindowsNext/Source/Core/example.hpp";
    diagnostic.line = 77;
    diagnostic.source_revision = "rev-42";
    diagnostic.analyzer_version = "MSVC";
    diagnostic.run_id = "run-42";
    diagnostic.reproduced = true;

    auto report = feedback.record(job, result, {diagnostic}, mtb::ai::StudioDomain::Shared, "run-42", 120);
    if (!report.result_valid || !report.evidence_recorded ||
        report.diagnostics_accepted != 1 || report.diagnostics_rejected != 0) return 2;
    if (triage.size() != 1 || intelligence.evidence().size() != 1) return 3;

    // Diagnostics from another revision/run must not contaminate this result.
    auto foreign = diagnostic;
    foreign.run_id = "run-other";
    auto second = feedback.record(job, result, {foreign}, mtb::ai::StudioDomain::Shared, "run-43", 121);
    if (!second.result_valid || second.diagnostics_rejected != 1 ||
        second.diagnostics_accepted != 0 || second.evidence_recorded) return 4;

    // A false pass is rejected by BuildPlan validation and cannot become evidence.
    auto invalid_result = result;
    invalid_result.state = JobState::Passed;
    invalid_result.exit_code = 1;
    auto rejected = feedback.record(job, invalid_result, {diagnostic},
        mtb::ai::StudioDomain::Shared, "run-44", 122);
    if (rejected.result_valid || intelligence.evidence().size() != 1) return 5;

    // A successful independent run creates a separate passing evidence record.
    auto passed = result;
    passed.state = JobState::Passed;
    passed.exit_code = 0;
    passed.log_excerpt = "build passed";
    auto success = feedback.record(job, passed, {}, mtb::ai::StudioDomain::Shared, "run-45", 123);
    if (!success.result_valid || !success.evidence_recorded ||
        intelligence.evidence().size() != 2) return 6;
    return 0;
}
