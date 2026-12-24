#pragma once

// MTBStudioX Pro — quarantined research evidence boundary.
// C++20, standard library only. This is a review gate, not an executor.
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace mtb::ai::v2::research {

enum class EvidenceKind : std::uint8_t { Formula, Algorithm, Pseudocode, CodeExcerpt, Explanation };
enum class ReviewState : std::uint8_t {
    Captured, Parsed, ProvenanceChecked, LicenceChecked, ReviewApproved, Rejected
};
enum class VerificationAuthority : std::uint8_t { None, TrustedResolver, HumanReviewer };

struct ResearchEvidence {
    std::string id;
    std::string title;
    std::string body;                 // Reference material only; never executed here.
    EvidenceKind kind = EvidenceKind::Explanation;
    std::string studio_scope = "Shared";
    std::string source_url;
    std::string source_title;
    std::string source_publisher;
    std::string source_version;       // Commit, release, paper version, or model revision.
    std::string retrieved_utc;
    std::string source_content_sha256;
    std::string licence_spdx;
    std::string licence_evidence_url;
    std::string licence_evidence_sha256;
    std::string provider;
    std::string model_revision;
    std::string evidence_notes;
    std::string content_fingerprint;  // FNV-1a identity only; not a security checksum.
    ReviewState state = ReviewState::Captured;
    VerificationAuthority provenance_authority = VerificationAuthority::None;
    VerificationAuthority licence_authority = VerificationAuthority::None;
};

struct IngestionResult {
    bool accepted = false;
    bool duplicate = false;
    std::string reason;
    std::string record_id;
};

class ResearchQuarantine final {
    static constexpr std::size_t kMaxRecords = 16384;
    static constexpr std::size_t kMaxBodyBytes = 256u * 1024u;
    static constexpr std::size_t kMaxFieldBytes = 4096u;
    std::vector<ResearchEvidence> records_;
    std::unordered_map<std::string, std::size_t> by_fingerprint_;

    static bool bounded(const std::string& value, std::size_t max, bool required = false) {
        return (!required || !value.empty()) && value.size() <= max;
    }
    static std::string fingerprint(const ResearchEvidence& item) {
        // Stable deduplication hint. Cryptographic source hashes are retained separately.
        std::uint64_t hash = 14695981039346656037ull;
        const auto add = [&](std::string_view value, std::uint64_t& h) {
            for (unsigned char c : value) { h ^= c; h *= 1099511628211ull; }
            h ^= 0xffu; h *= 1099511628211ull;
        };
        add(item.body, hash);
        add(item.source_url, hash);
        add(item.source_version, hash);
        static constexpr char digits[] = "0123456789abcdef";
        std::string out(16, '0');
        for (int i = 15; i >= 0; --i) { out[static_cast<std::size_t>(i)] = digits[hash & 0xfu]; hash >>= 4u; }
        return out;
    }
    static bool is_sha256(const std::string& value) {
        if (value.size() != 64) return false;
        for (unsigned char c : value)
            if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') ||
                  (c >= 'A' && c <= 'F'))) return false;
        return true;
    }
    static bool valid(const ResearchEvidence& item) {
        return bounded(item.id, 192, true) &&
            bounded(item.title, kMaxFieldBytes, true) &&
            bounded(item.body, kMaxBodyBytes, true) &&
            bounded(item.studio_scope, 64, true) &&
            bounded(item.source_url, kMaxFieldBytes) &&
            bounded(item.source_title, kMaxFieldBytes) &&
            bounded(item.source_publisher, kMaxFieldBytes) &&
            bounded(item.source_version, 256) &&
            bounded(item.retrieved_utc, 64) &&
            bounded(item.source_content_sha256, 128) &&
            bounded(item.licence_spdx, 128) &&
            bounded(item.licence_evidence_url, kMaxFieldBytes) &&
            bounded(item.licence_evidence_sha256, 128) &&
            bounded(item.provider, 64) &&
            bounded(item.model_revision, 256) &&
            bounded(item.evidence_notes, kMaxFieldBytes) &&
            static_cast<unsigned>(item.kind) <= static_cast<unsigned>(EvidenceKind::Explanation) &&
            static_cast<unsigned>(item.state) <= static_cast<unsigned>(ReviewState::Rejected) &&
            static_cast<unsigned>(item.provenance_authority) <= static_cast<unsigned>(VerificationAuthority::HumanReviewer) &&
            static_cast<unsigned>(item.licence_authority) <= static_cast<unsigned>(VerificationAuthority::HumanReviewer);
    }
public:
    IngestionResult capture_proposal(ResearchEvidence item) {
        item.id = "local:" + fingerprint(item);
        return capture(std::move(item));
    }
    IngestionResult capture(ResearchEvidence item) {
        if (!valid(item)) return {false, false, "Malformed or over-limit research evidence.", {}};
        if (item.state != ReviewState::Captured ||
            item.provenance_authority != VerificationAuthority::None ||
            item.licence_authority != VerificationAuthority::None)
            return {false, false, "New evidence must enter quarantine as unverified Captured data.", {}};
        item.content_fingerprint = fingerprint(item);
        const auto found = by_fingerprint_.find(item.content_fingerprint);
        if (found != by_fingerprint_.end()) {
            return {true, true, "Matching body/source/version already exists; existing record retained.", records_[found->second].id};
        }
        if (records_.size() >= kMaxRecords)
            return {false, false, "Research quarantine capacity reached.", {}};
        for (const auto& old : records_)
            if (old.id == item.id) return {false, false, "Research record ID already exists.", {}};
        const auto index = records_.size();
        const auto id = item.id;
        by_fingerprint_.emplace(item.content_fingerprint, index);
        records_.push_back(std::move(item));
        return {true, false, "Captured into quarantine; not trusted or executable.", id};
    }

    bool mark_parsed(const std::string& id) {
        auto* item = find_mutable(id);
        if (!item || item->state != ReviewState::Captured) return false;
        item->state = ReviewState::Parsed;
        return true;
    }

    bool verify_provenance(const std::string& id, VerificationAuthority authority,
                           const std::string& source_hash) {
        auto* item = find_mutable(id);
        if (!item || item->state != ReviewState::Parsed ||
            (authority != VerificationAuthority::TrustedResolver &&
             authority != VerificationAuthority::HumanReviewer) ||
            !is_sha256(source_hash) || item->source_url.empty() || item->source_title.empty() ||
            item->retrieved_utc.empty() || source_hash.size() != 64)
            return false;
        item->source_content_sha256 = source_hash;
        item->provenance_authority = authority;
        item->state = ReviewState::ProvenanceChecked;
        return true;
    }

    bool verify_licence(const std::string& id, VerificationAuthority authority,
                        const std::string& spdx, const std::string& evidence_url,
                        const std::string& evidence_hash) {
        auto* item = find_mutable(id);
        if (!item || item->state != ReviewState::ProvenanceChecked ||
            (authority != VerificationAuthority::TrustedResolver &&
             authority != VerificationAuthority::HumanReviewer) || spdx.empty() ||
            evidence_url.empty() || !is_sha256(evidence_hash) ||
            spdx.size() > 128 || evidence_url.size() > kMaxFieldBytes)
            return false;
        item->licence_spdx = spdx;
        item->licence_evidence_url = evidence_url;
        item->licence_evidence_sha256 = evidence_hash;
        item->licence_authority = authority;
        item->state = ReviewState::LicenceChecked;
        return true;
    }

    bool approve_for_knowledge(const std::string& id, VerificationAuthority authority,
                               const std::string& reviewer_notes) {
        auto* item = find_mutable(id);
        if (!item || item->state != ReviewState::LicenceChecked ||
            authority != VerificationAuthority::HumanReviewer ||
            reviewer_notes.empty() || reviewer_notes.size() > kMaxFieldBytes)
            return false;
        item->evidence_notes = reviewer_notes;
        item->state = ReviewState::ReviewApproved;
        return true;
    }

    bool reject(const std::string& id, const std::string& reason) {
        auto* item = find_mutable(id);
        if (!item || item->state == ReviewState::ReviewApproved ||
            item->state == ReviewState::Rejected || reason.empty() ||
            reason.size() > kMaxFieldBytes) return false;
        item->evidence_notes = reason;
        item->state = ReviewState::Rejected;
        return true;
    }

    const ResearchEvidence* find(const std::string& id) const {
        for (const auto& item : records_) if (item.id == id) return &item;
        return nullptr;
    }
private:
    ResearchEvidence* find_mutable(const std::string& id) {
        for (auto& item : records_) if (item.id == id) return &item;
        return nullptr;
    }
public:
    std::vector<ResearchEvidence> approved_for_studio(const std::string& studio) const {
        std::vector<ResearchEvidence> result;
        for (const auto& item : records_)
            if (item.state == ReviewState::ReviewApproved &&
                (item.studio_scope == "Shared" || item.studio_scope == studio))
                result.push_back(item);
        return result;
    }
    std::size_t size() const noexcept { return records_.size(); }
};

} // namespace mtb::ai::v2::research
