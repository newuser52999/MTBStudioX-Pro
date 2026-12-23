#include "mtbx/hi/license_authority.hpp"
namespace mtbx::hi::patch04 {
namespace {
bool contains_noncommercial_license(std::string_view expression) noexcept {
    // Conservative guard: SPDX expressions may contain multiple identifiers.
    // Reject any Creative Commons BY-NC identifier instead of enumerating versions.
    return expression.find("CC-BY-NC") != std::string_view::npos;
}
}
bool is_sha256(std::string_view value) noexcept {
    if (value.size() != 64u) return false;
    for (const char c : value) {
        const bool digit = c >= '0' && c <= '9';
        const bool lower = c >= 'a' && c <= 'f';
        const bool upper = c >= 'A' && c <= 'F';
        if (!digit && !lower && !upper) return false;
    }
    return true;
}
Evaluation evaluate(const Asset& asset, IntendedUse use, std::uint64_t now) noexcept {
    if (asset.asset_id.empty()) return {Decision::DenyMissingIdentity};
    if (!is_sha256(asset.sha256)) return {Decision::DenyMissingDigest};
    const auto& ev = asset.evidence;
    if (ev.spdx_id.empty() || ev.spdx_id == "NOASSERTION" || ev.spdx_id == "LicenseRef-Unknown")
        return {Decision::DenyMissingLicense};
    if (ev.state == EvidenceState::Missing || ev.state == EvidenceState::PendingReview)
        return {Decision::DenyUnverifiedEvidence};
    if (ev.state == EvidenceState::Rejected) return {Decision::DenyRejectedEvidence};
    if (!is_sha256(ev.asset_sha256) || ev.asset_sha256 != asset.sha256 ||
        ev.evidence_uri.empty() || ev.reviewer_id.empty() || ev.reviewed_at_unix == 0u)
        return {Decision::DenyScopeMismatch};
    if (ev.expires_at_unix != 0u && now > ev.expires_at_unix)
        return {Decision::DenyExpiredEvidence};
    bool kind_covered = false;
    switch (asset.kind) {
    case AssetKind::SourceCode: kind_covered = ev.covers_code; break;
    case AssetKind::ModelWeights: kind_covered = ev.covers_weights; break;
    case AssetKind::Dataset: kind_covered = ev.covers_dataset; break;
    case AssetKind::RuntimeBinary: kind_covered = ev.covers_runtime_binary; break;
    }
    if (!kind_covered) return {Decision::DenyScopeMismatch};
    if (contains_noncommercial_license(ev.spdx_id) && use != IntendedUse::PersonalLocal)
        return {Decision::DenyNonCommercial};
    bool use_granted = false;
    switch (use) {
    case IntendedUse::PersonalLocal: use_granted = ev.personal_local; break;
    case IntendedUse::CommercialInternal: use_granted = ev.commercial_internal; break;
    case IntendedUse::CommercialRedistribution: use_granted = ev.commercial_redistribution; break;
    }
    return {use_granted ? Decision::Allow : Decision::DenyUseNotGranted};
}
const char* decision_name(Decision d) noexcept {
    switch (d) {
    case Decision::DenyMissingIdentity: return "deny_missing_identity";
    case Decision::DenyMissingDigest: return "deny_missing_digest";
    case Decision::DenyMissingLicense: return "deny_missing_license";
    case Decision::DenyUnverifiedEvidence: return "deny_unverified_evidence";
    case Decision::DenyRejectedEvidence: return "deny_rejected_evidence";
    case Decision::DenyNonCommercial: return "deny_noncommercial";
    case Decision::DenyUseNotGranted: return "deny_use_not_granted";
    case Decision::DenyScopeMismatch: return "deny_scope_mismatch";
    case Decision::DenyExpiredEvidence: return "deny_expired_evidence";
    case Decision::Allow: return "allow";
    }
    return "deny_unknown";
}
}
