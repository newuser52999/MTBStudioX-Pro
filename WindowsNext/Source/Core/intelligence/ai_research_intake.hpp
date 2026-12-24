#pragma once

// Provider-neutral intake for Qwen / DeepSeek / human algorithm research.
// Model output is untrusted proposal data. Nothing is executed or marked verified
// until source, licence, benchmark and human review gates all pass.

#include "ai_knowledge_learning.hpp"

#include <algorithm>
#include <cstdint>
#include <mutex>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace mtb::ai::v2 {

enum class ResearchProvider : std::uint8_t { Qwen, DeepSeek, Human, OtherLocalModel };
enum class ResearchLicenceDisposition : std::uint8_t {
  Unknown, CommercialCompatible, Restricted, Incompatible, NotApplicable
};
enum class ResearchReviewState : std::uint8_t {
  Proposed, SourceReviewed, BenchmarkPassed, Approved, Rejected
};
enum class ResearchIntakeCode : std::uint8_t {
  Ok, Invalid, Duplicate, NotFound, InvalidTransition, LicenceNotCompatible,
  SourceEvidenceMissing, BenchmarkEvidenceMissing, CapacityReached, KnowledgeStoreRejected
};

struct ResearchContribution final {
  std::string id;
  std::string content_id;
  ResearchProvider provider = ResearchProvider::OtherLocalModel;
  std::string model_name;
  std::string model_version;
  std::string task_id;
  StudioDomain studio = StudioDomain::Shared;
  std::string algorithm_name;
  std::string summary;
  std::string formula;
  std::string implementation_notes;
  std::string limitations;
  std::string source_title;
  std::string source_url;
  std::string licence_id;
  std::string licence_evidence_url;
  ResearchLicenceDisposition licence = ResearchLicenceDisposition::Unknown;
  std::string reviewer;
  std::string benchmark_evidence;
  bool source_checked = false;
  bool benchmark_passed = false;
  bool human_approved = false;
  ResearchReviewState state = ResearchReviewState::Proposed;
};

struct ResearchIntakeResult final {
  ResearchIntakeCode code = ResearchIntakeCode::Invalid;
  std::string explanation;
  [[nodiscard]] bool ok() const noexcept { return code == ResearchIntakeCode::Ok; }
};

namespace research_detail {
inline bool bounded(std::string_view s, std::size_t max, bool required = false) noexcept {
  return s.size() <= max && (!required || !s.empty());
}
inline bool https_url(std::string_view s) noexcept {
  return s.size() > 8 && s.substr(0, 8) == "https://" &&
         s.find_first_of(" \t\r\n") == std::string_view::npos;
}
inline std::string canonical(const ResearchContribution& c) {
  std::string value;
  const auto add = [&](std::string_view part) {
    value += std::to_string(part.size());
    value.push_back(':');
    value.append(part);
    value.push_back('|');
  };
  add(c.model_name); add(c.model_version); add(c.task_id);
  add(std::to_string(static_cast<unsigned>(c.studio)));
  add(c.algorithm_name); add(c.summary); add(c.formula);
  add(c.implementation_notes); add(c.limitations);
  add(c.source_title); add(c.source_url);
  add(c.licence_id); add(c.licence_evidence_url);
  return value;
}
inline bool valid(const ResearchContribution& c) {
  return !c.id.empty() && bounded(c.id, 192) &&
    static_cast<unsigned>(c.provider) <= static_cast<unsigned>(ResearchProvider::OtherLocalModel) &&
    static_cast<unsigned>(c.studio) <= static_cast<unsigned>(StudioDomain::Simulation) &&
    bounded(c.model_name, 128, true) && bounded(c.model_version, 64) &&
    bounded(c.task_id, 192, true) && bounded(c.algorithm_name, 256, true) &&
    bounded(c.summary, 8192, true) && bounded(c.formula, 8192) &&
    bounded(c.implementation_notes, 16384) && bounded(c.limitations, 4096) &&
    bounded(c.source_title, 512) && bounded(c.source_url, 2048) &&
    bounded(c.licence_id, 128) && bounded(c.licence_evidence_url, 2048) &&
    bounded(c.reviewer, 128) && bounded(c.benchmark_evidence, 4096) &&
    static_cast<unsigned>(c.licence) <= static_cast<unsigned>(ResearchLicenceDisposition::NotApplicable) &&
    static_cast<unsigned>(c.state) <= static_cast<unsigned>(ResearchReviewState::Rejected);
}
} // namespace research_detail

class AiResearchIntake final {
  mutable std::mutex mutex_;
  std::vector<ResearchContribution> items_;
  std::size_t capacity_;

  ResearchContribution* find_locked(std::string_view id) noexcept {
    for (auto& item : items_) if (item.id == id) return &item;
    return nullptr;
  }

public:
  explicit AiResearchIntake(std::size_t capacity = 2048)
      : capacity_(std::max<std::size_t>(1, capacity)) {}

  // Submit untrusted model/human research. Submission can never set review flags.
  ResearchIntakeResult submit(ResearchContribution proposal) {
    proposal.source_checked = false;
    proposal.benchmark_passed = false;
    proposal.human_approved = false;
    proposal.reviewer.clear();
    proposal.benchmark_evidence.clear();
    proposal.licence = ResearchLicenceDisposition::Unknown;
    proposal.state = ResearchReviewState::Proposed;
    if (!research_detail::valid(proposal))
      return {ResearchIntakeCode::Invalid, "Research proposal failed field bounds or enum validation."};
    proposal.content_id = learning_detail::hex64(
        learning_detail::fnv1a64(research_detail::canonical(proposal)));
    std::lock_guard<std::mutex> lock(mutex_);
    for (const auto& item : items_) {
      if (item.content_id == proposal.content_id)
        return {ResearchIntakeCode::Duplicate, "Equivalent research contribution already exists."};
      if (item.id == proposal.id)
        return {ResearchIntakeCode::Duplicate, "Contribution ID already exists."};
    }
    if (items_.size() >= capacity_)
      return {ResearchIntakeCode::CapacityReached, "Research intake capacity reached; review or export existing proposals."};
    items_.push_back(std::move(proposal));
    return {ResearchIntakeCode::Ok, "Stored as untrusted proposal; not verified, executable or promoted."};
  }

  // Human reviewer must supply primary-source and licence evidence.
  ResearchIntakeResult review_source(std::string_view id, std::string source_title,
      std::string source_url, std::string licence_id, std::string licence_url,
      ResearchLicenceDisposition disposition, std::string reviewer) {
    if (!research_detail::bounded(source_title, 512, true) ||
        !research_detail::https_url(source_url) ||
        !research_detail::bounded(licence_id, 128, true) ||
        !research_detail::https_url(licence_url) ||
        !research_detail::bounded(reviewer, 128, true) ||
        static_cast<unsigned>(disposition) > static_cast<unsigned>(ResearchLicenceDisposition::NotApplicable))
      return {ResearchIntakeCode::Invalid, "Source review requires bounded title, HTTPS source, licence ID, HTTPS licence evidence and reviewer."};
    std::lock_guard<std::mutex> lock(mutex_);
    auto* item = find_locked(id);
    if (!item) return {ResearchIntakeCode::NotFound, "Research contribution not found."};
    if (item->state == ResearchReviewState::Approved || item->state == ResearchReviewState::Rejected)
      return {ResearchIntakeCode::InvalidTransition, "Finalised contributions cannot be edited."};
    item->source_title = std::move(source_title);
    item->source_url = std::move(source_url);
    item->licence_id = std::move(licence_id);
    item->licence_evidence_url = std::move(licence_url);
    item->licence = disposition;
    item->reviewer = std::move(reviewer);
    item->source_checked = true;
    item->state = ResearchReviewState::SourceReviewed;
    return {ResearchIntakeCode::Ok, "Source and licence evidence recorded for human review."};
  }

  ResearchIntakeResult record_benchmark(std::string_view id, bool passed,
                                        std::string evidence, std::string reviewer) {
    if (!passed || !research_detail::bounded(evidence, 4096, true) ||
        !research_detail::bounded(reviewer, 128, true))
      return {ResearchIntakeCode::BenchmarkEvidenceMissing,
              "A passing benchmark and bounded evidence with reviewer are required."};
    std::lock_guard<std::mutex> lock(mutex_);
    auto* item = find_locked(id);
    if (!item) return {ResearchIntakeCode::NotFound, "Research contribution not found."};
    if (item->state == ResearchReviewState::Approved || item->state == ResearchReviewState::Rejected)
      return {ResearchIntakeCode::InvalidTransition, "Finalised contributions cannot be edited."};
    if (!item->source_checked || item->licence != ResearchLicenceDisposition::CommercialCompatible)
      return {ResearchIntakeCode::LicenceNotCompatible,
              "Source must be reviewed and its licence explicitly classified commercially compatible first."};
    item->benchmark_evidence = std::move(evidence);
    item->benchmark_passed = true;
    item->reviewer = std::move(reviewer);
    item->state = ResearchReviewState::BenchmarkPassed;
    return {ResearchIntakeCode::Ok, "Benchmark evidence recorded; human promotion approval is still required."};
  }

  // Promotion creates a verified knowledge reference only after all review gates.
  // It stores notes/formulas as text; it never compiles or executes implementation content.
  ResearchIntakeResult approve_and_promote(std::string_view id, std::string reviewer,
                                            EnhancedKnowledgeBase& knowledge) {
    if (!research_detail::bounded(reviewer, 128, true))
      return {ResearchIntakeCode::Invalid, "A named human reviewer is required."};
    ResearchContribution snapshot;
    {
      std::lock_guard<std::mutex> lock(mutex_);
      auto* item = find_locked(id);
      if (!item) return {ResearchIntakeCode::NotFound, "Research contribution not found."};
      if (item->state == ResearchReviewState::Approved || item->state == ResearchReviewState::Rejected)
        return {ResearchIntakeCode::InvalidTransition, "Contribution is already finalised."};
      if (!item->source_checked || item->source_url.empty() ||
          item->licence_evidence_url.empty())
        return {ResearchIntakeCode::SourceEvidenceMissing, "Primary source and licence evidence must be reviewed."};
      if (item->licence != ResearchLicenceDisposition::CommercialCompatible)
        return {ResearchIntakeCode::LicenceNotCompatible, "Licence is unknown, restricted, incompatible or not approved for commercial use."};
      if (!item->benchmark_passed || item->benchmark_evidence.empty())
        return {ResearchIntakeCode::BenchmarkEvidenceMissing, "A passing benchmark is required before promotion."};
      snapshot = *item;
    }

    KnowledgeEntry entry;
    entry.id = "research:" + snapshot.content_id;
    entry.domain = snapshot.studio == StudioDomain::Game ? "game" :
      snapshot.studio == StudioDomain::Asset3D ? "asset3d" :
      snapshot.studio == StudioDomain::Animation ? "animation" :
      snapshot.studio == StudioDomain::Movie ? "movie" :
      snapshot.studio == StudioDomain::Simulation ? "simulation" : "shared";
    entry.title = snapshot.algorithm_name;
    entry.content = snapshot.summary + "\nFormula: " + snapshot.formula +
      "\nImplementation notes (reference only): " + snapshot.implementation_notes +
      "\nLimitations: " + snapshot.limitations +
      "\nBenchmark evidence: " + snapshot.benchmark_evidence;
    entry.tags = {"algorithm", "research", snapshot.provider == ResearchProvider::Qwen ? "qwen" :
      snapshot.provider == ResearchProvider::DeepSeek ? "deepseek" :
      snapshot.provider == ResearchProvider::Human ? "human" : "local-model"};
    entry.source = snapshot.source_title + " | " + snapshot.source_url +
      " | Licence: " + snapshot.licence_id + " | Licence evidence: " +
      snapshot.licence_evidence_url + " | Model: " + snapshot.model_name +
      " " + snapshot.model_version + " | Reviewer: " + reviewer;
    entry.verified = true;
    entry.confidence = 100;
    entry.timestamp = 0; // caller may timestamp via a separate trusted clock service.
    if (!knowledge.upsert(entry))
      return {ResearchIntakeCode::KnowledgeStoreRejected, "Knowledge store rejected the bounded promotion record."};

    std::lock_guard<std::mutex> lock(mutex_);
    auto* item = find_locked(id);
    if (!item) return {ResearchIntakeCode::NotFound, "Contribution disappeared before finalisation."};
    item->human_approved = true;
    item->reviewer = std::move(reviewer);
    item->state = ResearchReviewState::Approved;
    return {ResearchIntakeCode::Ok, "Human-approved, source-reviewed, licence-reviewed and benchmarked reference promoted; no code was executed."};
  }

  ResearchIntakeResult reject(std::string_view id, std::string reviewer, std::string reason) {
    if (!research_detail::bounded(reviewer, 128, true) ||
        !research_detail::bounded(reason, 2048, true))
      return {ResearchIntakeCode::Invalid, "Rejection requires reviewer and reason."};
    std::lock_guard<std::mutex> lock(mutex_);
    auto* item = find_locked(id);
    if (!item) return {ResearchIntakeCode::NotFound, "Research contribution not found."};
    if (item->state == ResearchReviewState::Approved || item->state == ResearchReviewState::Rejected)
      return {ResearchIntakeCode::InvalidTransition, "Contribution is already finalised."};
    item->reviewer = std::move(reviewer);
    item->limitations = "Rejected: " + reason + "\n" + item->limitations;
    item->state = ResearchReviewState::Rejected;
    return {ResearchIntakeCode::Ok, "Contribution rejected with a retained explanation."};
  }

  [[nodiscard]] bool get(std::string_view id, ResearchContribution& out) const {
    std::lock_guard<std::mutex> lock(mutex_);
    for (const auto& item : items_) if (item.id == id) { out = item; return true; }
    return false;
  }

  [[nodiscard]] std::size_t size() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return items_.size();
  }
};

} // namespace mtb::ai::v2
