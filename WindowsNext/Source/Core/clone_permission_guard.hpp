#pragma once

// Permission, original-file preservation, and online-consent guard for Universal Clone Mode.
// Reuses clone_workspace.hpp and clone_source_importer.hpp without duplication.
// C++20, header-only, local-first.

#include "clone_source_importer.hpp"
#include "clone_workspace.hpp"

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>
#include <utility>

namespace mtb::clone {

enum class PermissionDenialReason : std::uint8_t {
    None,
    SourceNotAuthorised,
    MissingOwnershipOrRightDeclaration,
    OnlineProcessingNotApproved,
    LocalModelUnavailable,
    OriginalsWouldBeModified,
    UnsafeStagingPath,
    SymbolicLinkDisallowed,
    LicenceAuditRequired
};

[[nodiscard]] constexpr std::string_view permission_denial_reason_name(
    const PermissionDenialReason reason) noexcept
{
    switch (reason) {
    case PermissionDenialReason::None:
        return "None";
    case PermissionDenialReason::SourceNotAuthorised:
        return "SourceNotAuthorised";
    case PermissionDenialReason::MissingOwnershipOrRightDeclaration:
        return "MissingOwnershipOrRightDeclaration";
    case PermissionDenialReason::OnlineProcessingNotApproved:
        return "OnlineProcessingNotApproved";
    case PermissionDenialReason::LocalModelUnavailable:
        return "LocalModelUnavailable";
    case PermissionDenialReason::OriginalsWouldBeModified:
        return "OriginalsWouldBeModified";
    case PermissionDenialReason::UnsafeStagingPath:
        return "UnsafeStagingPath";
    case PermissionDenialReason::SymbolicLinkDisallowed:
        return "SymbolicLinkDisallowed";
    case PermissionDenialReason::LicenceAuditRequired:
        return "LicenceAuditRequired";
    }
    return "Unknown";
}

struct PermissionAuditRequest {
    std::vector<SourceItem> sources{};
    std::vector<ImportCandidate> import_candidates{};
    CloneOptions clone_options{};
    ImportPolicy import_policy{};
    std::string source_root_label{};
    std::string staging_root_label{};
    std::string output_root_label{};
    bool require_explicit_source_right_declaration = true;
    bool require_separate_staging_and_output = true;
    bool forbid_inplace_overwrite = true;
};

struct PermissionAuditReport {
    bool allowed = false;
    PermissionDenialReason primary_denial = PermissionDenialReason::None;
    bool originals_preserved = true;
    bool online_transfer_permitted = false;
    std::size_t authorised_sources = 0U;
    std::size_t licence_flagged_sources = 0U;
    std::vector<std::string> warnings{};
    std::vector<std::string> violations{};

    [[nodiscard]] explicit operator bool() const noexcept
    {
        return allowed && primary_denial == PermissionDenialReason::None;
    }
};

class ClonePermissionGuard final {
public:
    [[nodiscard]] static PermissionAuditReport evaluate(
        const PermissionAuditRequest& request)
    {
        PermissionAuditReport report;
        report.originals_preserved = true;
        report.online_transfer_permitted = false;

        auto deny = [&](const PermissionDenialReason reason, std::string msg) {
            if (report.primary_denial == PermissionDenialReason::None) {
                report.primary_denial = reason;
            }
            report.allowed = false;
            report.violations.push_back(std::move(msg));
        };

        if (request.forbid_inplace_overwrite &&
            (request.clone_options.delete_originals_after_success ||
             !same_root_safe(
                 request.source_root_label,
                 request.staging_root_label,
                 request.output_root_label,
                 request.require_separate_staging_and_output)))
        {
            report.originals_preserved = false;
            deny(
                PermissionDenialReason::OriginalsWouldBeModified,
                "Originals must remain isolated from staging/output and cannot "
                "be automatically deleted.");
        }

        const ProcessingMode mode = request.clone_options.processing.mode;
        if (mode == ProcessingMode::OnlineAI ||
            mode == ProcessingMode::HybridAI)
        {
            if (!request.clone_options.processing.online_approved) {
                deny(
                    PermissionDenialReason::OnlineProcessingNotApproved,
                    "Online or hybrid AI processing requires explicit online "
                    "approval.");
            } else {
                report.online_transfer_permitted = true;
            }
        }
        if ((mode == ProcessingMode::LocalAI ||
             mode == ProcessingMode::HybridAI) &&
            !request.clone_options.processing.local_model_available)
        {
            deny(
                PermissionDenialReason::LocalModelUnavailable,
                "Selected AI processing mode requires an available local model.");
        }

        if (request.sources.empty()) {
            deny(
                PermissionDenialReason::MissingOwnershipOrRightDeclaration,
                "At least one declared source item is required.");
        }

        for (const auto& src : request.sources) {
            if (!src.user_authorised ||
                src.source_id.empty() ||
                src.display_name.empty())
            {
                deny(
                    PermissionDenialReason::SourceNotAuthorised,
                    "Source '" + src.source_id +
                        "' lacks explicit user authorization.");
                continue;
            }
            ++report.authorised_sources;
            if (src.has_required_licence_notices) {
                ++report.licence_flagged_sources;
            }
        }

        if (request.require_explicit_source_right_declaration &&
            report.authorised_sources != request.sources.size())
        {
            deny(
                PermissionDenialReason::MissingOwnershipOrRightDeclaration,
                "All imported sources must have explicit user right/permission "
                "confirmation.");
        }

        ImportPolicy effective_policy = request.import_policy;
        effective_policy.require_authorisation = true;
        effective_policy.reject_symbolic_links = true;

        if (!request.import_candidates.empty()) {
            const ImportPlan plan = CloneSourceImporter::plan(
                request.import_candidates, effective_policy);
            if (!plan) {
                if (plan.error == ImportError::SymbolicLinkRejected) {
                    deny(
                        PermissionDenialReason::SymbolicLinkDisallowed,
                        "Symbolic links are rejected by CloneSourceImporter.");
                } else if (plan.error == ImportError::UnauthorisedSource) {
                    deny(
                        PermissionDenialReason::SourceNotAuthorised,
                        "One or more import candidates are not user-authorized.");
                } else {
                    deny(
                        PermissionDenialReason::UnsafeStagingPath,
                        "Import candidate batch failed path or budget safety checks.");
                }
            }
        }

        if (report.licence_flagged_sources > 0U) {
            report.warnings.push_back(
                "One or more sources carry third-party licence notices that "
                "must be preserved in output.");
        }

        report.allowed = report.violations.empty() &&
            report.primary_denial == PermissionDenialReason::None;
        if (!report.allowed) report.online_transfer_permitted = false;
        return report;
    }

    [[nodiscard]] static bool workspace_preserves_originals(
        const CloneWorkspace& workspace) noexcept
    {
        return !workspace.may_delete_originals() &&
            workspace.snapshot().originals_preserved;
    }

private:
    // A root label as path segments, compared without case and with either
    // separator. A leading separator is kept as an empty first segment, so
    // "/" and "\\" are the root that contains every absolute label. "." and
    // empty segments are dropped and ".." removes the previous segment.
    struct Label {
        std::vector<std::string> segments{};
        bool valid = true;
        [[nodiscard]] bool empty() const noexcept { return segments.empty(); }
    };

    [[nodiscard]] static Label normalize_label(const std::string_view in)
    {
        Label out;
        std::string segment;
        bool absolute = false;
        auto flush = [&] {
            if (segment.empty() || segment == ".") {
                // Same folder.
            } else if (segment == "..") {
                // Climbing above the start (or above an absolute root) has no
                // safe meaning for a root label.
                if (out.segments.empty() ||
                    (out.segments.size() == 1U && absolute)) {
                    out.valid = false;
                } else {
                    out.segments.pop_back();
                }
            } else {
                out.segments.push_back(segment);
            }
            segment.clear();
        };
        for (std::size_t i = 0; i < in.size(); ++i) {
            const char ch = in[i];
            if (ch == '/' || ch == '\\') {
                if (i == 0U) {
                    absolute = true;
                    out.segments.emplace_back();
                }
                flush();
            } else {
                segment.push_back(static_cast<char>(
                    std::tolower(static_cast<unsigned char>(ch))));
            }
        }
        flush();
        return out;
    }

    [[nodiscard]] static bool same_root_safe(
        const std::string_view source_root,
        const std::string_view staging_root,
        const std::string_view output_root,
        const bool require_separate)
    {
        const Label src = normalize_label(source_root);
        const Label stg = normalize_label(staging_root);
        const Label out = normalize_label(output_root);

        if (!src.valid || !stg.valid || !out.valid) {
            return false;
        }
        if (src.empty() && stg.empty() && out.empty()) {
            return false;
        }
        if (require_separate && (src.empty() || stg.empty() || out.empty())) {
            return false;
        }
        if (!src.empty() && !stg.empty() && paths_overlap(src, stg)) {
            return false;
        }
        if (!src.empty() && !out.empty() && paths_overlap(src, out)) {
            return false;
        }
        if (require_separate && !stg.empty() && !out.empty() &&
            paths_overlap(stg, out))
        {
            return false;
        }
        return true;
    }

    // True when one label is the other or contains it.
    [[nodiscard]] static bool paths_overlap(const Label& a, const Label& b)
    {
        const std::size_t n = (std::min)(a.segments.size(), b.segments.size());
        for (std::size_t i = 0; i < n; ++i) {
            if (a.segments[i] != b.segments[i]) {
                return false;
            }
        }
        return true;
    }
};

} // namespace mtb::clone