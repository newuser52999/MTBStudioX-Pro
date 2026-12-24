#include "../../Source/Core/intelligence/ai_research_intake.hpp"

#include <iostream>
#include <string>

namespace {
int failures = 0;
void check(bool ok, const char* label) {
  if (!ok) { ++failures; std::cerr << "FAIL: " << label << '\n'; }
}
mtb::ai::v2::ResearchContribution proposal(std::string id) {
  using namespace mtb::ai::v2;
  ResearchContribution c;
  c.id = std::move(id);
  c.provider = ResearchProvider::Qwen;
  c.model_name = "Qwen";
  c.model_version = "local-or-api-version-recorded-by-adapter";
  c.task_id = "research-restir";
  c.studio = StudioDomain::Game;
  c.algorithm_name = "Reservoir-based spatio-temporal importance resampling";
  c.summary = "Candidate algorithm summary with bounded, reviewable evidence.";
  c.formula = "w = target_pdf / proposal_pdf";
  c.implementation_notes = "Reference notes only; not executable.";
  c.limitations = "Requires unbiased estimator and temporal validation.";
  // Deliberately hostile claims from model text must be ignored at intake.
  c.source_checked = true;
  c.benchmark_passed = true;
  c.human_approved = true;
  c.licence = ResearchLicenceDisposition::CommercialCompatible;
  c.state = ResearchReviewState::Approved;
  return c;
}
}

int main() {
  using namespace mtb::ai::v2;
  AiResearchIntake intake(8);
  EnhancedKnowledgeBase knowledge;

  auto c = proposal("qwen-restir-1");
  auto result = intake.submit(c);
  check(result.ok(), "Qwen proposal accepted into untrusted intake");
  ResearchContribution stored;
  check(intake.get("qwen-restir-1", stored), "Proposal can be retrieved");
  check(!stored.source_checked && !stored.benchmark_passed &&
        !stored.human_approved && stored.licence == ResearchLicenceDisposition::Unknown &&
        stored.state == ResearchReviewState::Proposed,
        "Model-supplied approval and licence claims are forcibly reset");

  check(intake.approve_and_promote("qwen-restir-1", "reviewer", 1000, knowledge).code ==
        ResearchIntakeCode::SourceEvidenceMissing,
        "Cannot promote without independent source and licence review");

  check(intake.review_source("qwen-restir-1", "Paper", "http://example.org/paper",
        "MIT", "https://opensource.org/license/mit", ResearchLicenceDisposition::CommercialCompatible,
        "reviewer").code == ResearchIntakeCode::Invalid,
        "Non-HTTPS source is rejected");
  check(intake.review_source("qwen-restir-1", "Paper",
        "https://example.org/paper", "CC-BY-NC-4.0",
        "https://creativecommons.org/licenses/by-nc/4.0/",
        ResearchLicenceDisposition::Incompatible, "reviewer").ok(),
        "Source review records incompatible licence without granting promotion");

  check(intake.record_benchmark("qwen-restir-1", true, "tests pass", "reviewer").code ==
        ResearchIntakeCode::LicenceNotCompatible,
        "Incompatible licence blocks benchmark promotion stage");

  auto d = proposal("deepseek-restir-1");
  d.provider = ResearchProvider::DeepSeek;
  d.model_name = "DeepSeek";
  check(intake.submit(d).ok(), "DeepSeek contribution can be independently submitted");
  check(intake.submit(d).code == ResearchIntakeCode::Duplicate,
        "Duplicate model contribution rejected");
  check(intake.review_source("deepseek-restir-1", "Primary paper",
        "https://example.org/restir", "MIT",
        "https://opensource.org/license/mit",
        ResearchLicenceDisposition::CommercialCompatible, "reviewer").ok(),
        "Commercial-compatible licence recorded only by reviewer");
  check(intake.approve_and_promote("deepseek-restir-1", "reviewer", 2000, knowledge).code ==
        ResearchIntakeCode::BenchmarkEvidenceMissing,
        "Source review alone cannot promote without benchmark evidence");
  check(intake.record_benchmark("deepseek-restir-1", true,
        "Deterministic benchmark: regression suite passed; quality metric recorded.",
        "benchmark-reviewer").ok(),
        "Passing benchmark evidence recorded");
  check(intake.approve_and_promote("deepseek-restir-1", "final-reviewer", 2000, knowledge).ok(),
        "Human approval promotes fully reviewed research into knowledge base");
  check(knowledge.size() == 1, "Only approved contribution enters knowledge base");
  const auto hits = knowledge.search_bm25("reservoir spatio temporal resampling",
        StudioDomain::Game, false, 5, true);
  check(!hits.empty() && hits.front().entry.verified,
        "Approved research is searchable as verified knowledge");
  check(intake.get("deepseek-restir-1", stored) &&
        stored.state == ResearchReviewState::Approved && stored.human_approved,
        "Approved state and reviewer decision are retained");

  auto rejected = proposal("qwen-rejected");
  check(intake.submit(rejected).ok(), "Second Qwen proposal accepted");
  check(intake.reject("qwen-rejected", "reviewer", "No credible primary source.").ok(),
        "Reviewer can reject with a retained reason");
  check(intake.approve_and_promote("qwen-rejected", "reviewer", 3000, knowledge).code ==
        ResearchIntakeCode::InvalidTransition,
        "Rejected contribution cannot later be promoted");

  auto unknown = proposal("unknown-licence");
  check(intake.submit(unknown).ok(), "Unknown licence proposal accepted for review");
  check(intake.review_source("unknown-licence", "Paper",
        "https://example.org/paper", "Unknown",
        "https://example.org/licence",
        ResearchLicenceDisposition::Unknown, "reviewer").ok(),
        "Unknown licence remains explicitly unknown");
  check(intake.record_benchmark("unknown-licence", true, "benchmark passed", "reviewer").code ==
        ResearchIntakeCode::LicenceNotCompatible,
        "Unknown licence cannot pass commercial compatibility gate");

  auto malformed = proposal("bad-fields");
  malformed.summary.assign(9000, 'x');
  check(intake.submit(malformed).code == ResearchIntakeCode::Invalid,
        "Oversized model response rejected before storage");

  std::cout << "ai_research_intake_test: " << (failures == 0 ? "PASS" : "FAIL")
            << " (" << failures << " failures)\n";
  return failures == 0 ? 0 : 1;
}
