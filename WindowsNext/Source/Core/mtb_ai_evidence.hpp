#pragma once
// MTBStudioX Pro — Evidence-backed AI learning gate.
// C++17, header-only. This ledger is deliberately separate from model training:
// it records reproducible validation evidence and decides whether a strategy
// has enough independent support to be promoted into verified knowledge.
#include "mtb_ai_intelligence.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iterator>
#include <set>
#include <string>
#include <tuple>
#include <vector>

namespace mtb::ai {

enum class EvidenceKind : std::uint8_t {
    UnitTest, IntegrationTest, Benchmark, StaticAnalysis, ManualReview
};
enum class EvidenceOutcome : std::uint8_t { Passed, Partial, Failed };

struct StrategyEvidence {
    std::string evidence_id;
    std::string strategy_id;
    StudioDomain studio = StudioDomain::Shared;
    EvidenceKind kind = EvidenceKind::UnitTest;
    EvidenceOutcome outcome = EvidenceOutcome::Partial;
    // A run is independent only when run_id differs. Retries/copies must retain
    // the original run_id; suite and revision are retained for auditability.
    std::string run_id;
    std::string suite;
    std::string source_revision;
    std::string artifact_hash;
    std::string provenance;
    std::string note;
    double quality_score = 0.0;
    std::uint64_t recorded_tick = 0;
};

struct EvidenceAssessment {
    bool eligible_for_verified_promotion = false;
    std::size_t independent_passes = 0;
    std::size_t independent_failures = 0;
    std::size_t distinct_passing_suites = 0;
    double posterior_mean = 0.0;
    double confidence_lower_bound = 0.0;
    std::vector<std::string> warnings;
};

class StrategyEvidenceLedger {
    std::vector<StrategyEvidence> records_;
    static constexpr std::size_t kMaxRecords = 8192;

    static bool valid(const StrategyEvidence& e) {
        return !e.evidence_id.empty() && e.evidence_id.size() <= 128 &&
            !e.strategy_id.empty() && e.strategy_id.size() <= 256 &&
            static_cast<unsigned>(e.studio) <= static_cast<unsigned>(StudioDomain::Simulation) &&
            static_cast<unsigned>(e.kind) <= static_cast<unsigned>(EvidenceKind::ManualReview) &&
            static_cast<unsigned>(e.outcome) <= static_cast<unsigned>(EvidenceOutcome::Failed) &&
            !e.run_id.empty() && e.run_id.size() <= 128 &&
            !e.suite.empty() && e.suite.size() <= 256 &&
            !e.source_revision.empty() && e.source_revision.size() <= 128 &&
            e.artifact_hash.size() <= 256 && !e.provenance.empty() && e.provenance.size() <= 512 &&
            e.note.size() <= 2048 && std::isfinite(e.quality_score) &&
            e.quality_score >= 0.0 && e.quality_score <= 1.0;
    }

public:
    std::size_t size() const noexcept { return records_.size(); }
    const std::vector<StrategyEvidence>& records() const noexcept { return records_; }

    bool record(const StrategyEvidence& evidence) {
        if (!valid(evidence)) return false;
        const auto duplicate = std::find_if(records_.begin(), records_.end(),
            [&](const StrategyEvidence& item) {
                return item.evidence_id == evidence.evidence_id;
            });
        if (duplicate != records_.end()) return false;
        if (records_.size() >= kMaxRecords) return false;
        records_.push_back(evidence);
        return true;
    }

    EvidenceAssessment assess(const std::string& strategy_id,
                              StudioDomain target_studio,
                              std::size_t minimum_independent_passes = 3,
                              std::size_t minimum_distinct_suites = 2) const {
        EvidenceAssessment result;
        if (strategy_id.empty() || minimum_independent_passes == 0 ||
            minimum_distinct_suites == 0) {
            result.warnings.push_back("Invalid strategy or promotion thresholds.");
            return result;
        }

        // A run_id is the unit of independence. Multiple evidence rows from
        // the same run count once; the strongest outcome is not allowed to
        // erase a failure from that run.
        struct RunSummary {
            bool passed = false;
            bool failed = false;
            double quality = 0.0;
            std::string run_key;
            std::set<std::string> suites;
            StudioDomain studio = StudioDomain::Shared;
        };
        std::vector<RunSummary> runs;
        for (const auto& e : records_) {
            if (e.strategy_id != strategy_id) continue;
            const double affinity = studio_transfer_weight(e.studio, target_studio);
            if (affinity < 0.40) continue;
            // Keep run identity explicit; no evidence row can manufacture an
            // additional independent pass by changing its evidence_id.
            const auto key = e.run_id + "\x1f" +
                std::to_string(static_cast<unsigned>(e.studio));
            auto found = std::find_if(runs.begin(), runs.end(),
                [&](const RunSummary& r) { return r.run_key == key; });
            if (found == runs.end()) {
                runs.push_back({false, false, 0.0, key, {}, e.studio});
                found = std::prev(runs.end());
            }
            found->passed = found->passed || e.outcome == EvidenceOutcome::Passed;
            found->failed = found->failed || e.outcome == EvidenceOutcome::Failed;
            found->quality = std::max(found->quality, e.quality_score * affinity);
            if (e.outcome == EvidenceOutcome::Passed) found->suites.insert(e.suite);
        }

        std::set<std::string> passing_suites;
        double alpha = 1.0; // Beta(1,1) prior; transparent evidence summary.
        double beta = 1.0;
        for (const auto& run : runs) {
            if (run.failed) {
                ++result.independent_failures;
                beta += 1.0;
                result.warnings.push_back("Independent run failed: " + run.run_key.substr(0, run.run_key.find('\x1f')));
            } else if (run.passed) {
                ++result.independent_passes;
                alpha += std::max(0.25, run.quality);
                passing_suites.insert(run.suites.begin(), run.suites.end());
            } else {
                beta += 0.5;
            }
        }
        result.distinct_passing_suites = passing_suites.size();
        result.posterior_mean = alpha / (alpha + beta);
        // Conservative Wilson lower bound over independent binary runs.
        const double n = static_cast<double>(result.independent_passes + result.independent_failures);
        if (n > 0.0) {
            constexpr double z = 1.96;
            const double p = static_cast<double>(result.independent_passes) / n;
            const double z2 = z * z;
            const double denom = 1.0 + z2 / n;
            const double center = p + z2 / (2.0 * n);
            const double margin = z * std::sqrt((p * (1.0 - p) / n) + z2 / (4.0 * n * n));
            result.confidence_lower_bound = std::max(0.0, (center - margin) / denom);
        }
        result.eligible_for_verified_promotion =
            result.independent_passes >= minimum_independent_passes &&
            result.distinct_passing_suites >= minimum_distinct_suites &&
            result.independent_failures == 0 &&
            result.confidence_lower_bound >= 0.40;
        if (!result.eligible_for_verified_promotion)
            result.warnings.push_back("Evidence threshold not met; retain as experimental, not verified.");
        return result;
    }
};


// Policy wrapper for production callers that require evidence-gated promotion.
// Keep raw IntelligenceCore available for backward compatibility, but route
// new verified-learning workflows through this facade.
class EvidenceGatedIntelligence {
    IntelligenceCore core_;
    StrategyEvidenceLedger evidence_;

public:
    IntelligenceCore& core() noexcept { return core_; }
    const IntelligenceCore& core() const noexcept { return core_; }
    StrategyEvidenceLedger& evidence() noexcept { return evidence_; }
    const StrategyEvidenceLedger& evidence() const noexcept { return evidence_; }

    bool record_outcome(const MemoryEpisode& episode) {
        // Outcomes remain episodic experience; they are not test evidence.
        return core_.learn_from_outcome(episode, false);
    }

    bool record_evidence(const StrategyEvidence& item) {
        return evidence_.record(item);
    }

    EvidenceAssessment assess(const std::string& strategy_id,
                              StudioDomain target_studio,
                              std::size_t minimum_independent_passes = 3,
                              std::size_t minimum_distinct_suites = 2) const {
        return evidence_.assess(strategy_id, target_studio,
                                minimum_independent_passes,
                                minimum_distinct_suites);
    }

    bool promote_if_verified(const LocalKnowledgeEntry& candidate,
                             StudioDomain target_studio,
                             std::size_t minimum_independent_passes = 3,
                             std::size_t minimum_distinct_suites = 2) {
        if (!candidate.verified || candidate.id.empty() ||
            studio_from_domain_string(candidate.domain) != target_studio) return false;
        const auto assessment = assess(candidate.id, target_studio,
                                       minimum_independent_passes,
                                       minimum_distinct_suites);
        if (!assessment.eligible_for_verified_promotion) return false;
        return core_.knowledge().upsert(candidate);
    }
};

} // namespace mtb::ai
