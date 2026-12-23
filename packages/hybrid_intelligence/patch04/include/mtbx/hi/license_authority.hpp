// MTBSTUDIOX PRO | Hybrid Intelligence | P0 Patch 04
// Conservative model/code/data licence evidence gate. Metadata only; does not grant rights.
#pragma once
#include <cstdint>
#include <string>
#include <string_view>
namespace mtbx::hi::patch04 {
enum class AssetKind : std::uint8_t { SourceCode, ModelWeights, Dataset, RuntimeBinary };
enum class IntendedUse : std::uint8_t { PersonalLocal, CommercialInternal, CommercialRedistribution };
enum class EvidenceState : std::uint8_t { Missing, PendingReview, Verified, Rejected };
enum class Decision : std::uint8_t { DenyMissingIdentity, DenyMissingDigest, DenyMissingLicense,
    DenyUnverifiedEvidence, DenyRejectedEvidence, DenyNonCommercial,
    DenyUseNotGranted, DenyScopeMismatch, DenyExpiredEvidence, Allow };
struct LicenseEvidence {
    std::string spdx_id{};
    std::string asset_sha256{};
    std::string evidence_uri{};
    std::string reviewer_id{};
    std::uint64_t reviewed_at_unix{0};
    std::uint64_t expires_at_unix{0}; // zero means no expiry was recorded
    EvidenceState state{EvidenceState::Missing};
    bool personal_local{false};
    bool commercial_internal{false};
    bool commercial_redistribution{false};
    bool covers_code{false};
    bool covers_weights{false};
    bool covers_dataset{false};
    bool covers_runtime_binary{false};
};
struct Asset {
    std::string asset_id{};
    AssetKind kind{AssetKind::ModelWeights};
    std::string sha256{};
    LicenseEvidence evidence{};
};
struct Evaluation {
    Decision decision{Decision::DenyMissingIdentity};
    [[nodiscard]] constexpr bool allowed() const noexcept { return decision == Decision::Allow; }
};
[[nodiscard]] bool is_sha256(std::string_view value) noexcept;
[[nodiscard]] Evaluation evaluate(const Asset& asset, IntendedUse use,
                                  std::uint64_t now_unix) noexcept;
[[nodiscard]] const char* decision_name(Decision decision) noexcept;
}
