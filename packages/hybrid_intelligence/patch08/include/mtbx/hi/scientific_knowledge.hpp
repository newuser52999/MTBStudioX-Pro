// MTBSTUDIOX PRO | Hybrid Intelligence | P2 Patch 08
// Provenance-aware scientific knowledge evaluation. C++20, standard library only.
#pragma once
#include <cstdint>
#include <string>
#include <vector>
namespace mtbx::hi::patch08 {
enum class EvidencePolarity : std::uint8_t { Supports=0, Refutes=1, ContextOnly=2 };
enum class EvidenceMethod : std::uint8_t { Analytical=0, ControlledExperiment=1, Benchmark=2, Simulation=3, PeerReviewedSource=4, ExpertReview=5, Anecdotal=6 };
enum class ClaimStatus : std::uint8_t { InsufficientEvidence=0, Supported=1, Refuted=2, Contested=3, NeedsReplication=4 };
struct Evidence {
    std::string evidence_id;
    std::string source_id;       // Distinct source identity prevents counting duplicates as independent.
    std::string content_hash;    // SHA-256 or immutable artifact identifier; content itself may remain private.
    std::string method_version;
    EvidenceMethod method{EvidenceMethod::Anecdotal};
    EvidencePolarity polarity{EvidencePolarity::ContextOnly};
    double reliability{0.0};     // Reviewed estimate in [0,1], not a probability of truth.
    double reproducibility{0.0}; // [0,1], based on recorded repeatability.
    bool independently_reviewed{false};
    bool license_cleared{false};
    bool privacy_cleared{false};
};
struct KnowledgeClaim {
    std::string claim_id;
    std::string domain;          // e.g. rendering, acoustics, physics, animation, software.
    std::string statement;       // One falsifiable proposition, not a vague topic.
    std::string conditions;      // Hardware, workload, version, units and boundary conditions.
    std::string limitations;
    std::string lesson;
    std::vector<Evidence> evidence;
};
struct EvaluationPolicy {
    double minimum_evidence_weight{1.0};
    double minimum_margin{0.25};
    std::uint32_t minimum_independent_sources{2u};
    bool require_reviewed{true};
    bool require_license_clearance{true};
    bool require_privacy_clearance{true};
};
struct ClaimEvaluation {
    ClaimStatus status{ClaimStatus::InsufficientEvidence};
    double support_weight{0.0};
    double refute_weight{0.0};
    std::uint32_t independent_support_sources{0};
    std::uint32_t independent_refute_sources{0};
    std::uint32_t excluded_evidence{0};
};
[[nodiscard]] bool valid_evidence(const Evidence&) noexcept;
[[nodiscard]] bool valid_claim(const KnowledgeClaim&) noexcept;
[[nodiscard]] ClaimEvaluation evaluate_claim(const KnowledgeClaim&,const EvaluationPolicy& = {}) noexcept;
// Returns evidence-cleared lesson candidates only; it does not update model weights.
[[nodiscard]] bool eligible_for_learning(const KnowledgeClaim&,const ClaimEvaluation&,const EvaluationPolicy& = {}) noexcept;
} // namespace mtbx::hi::patch08
