#pragma once

// Project analyzer for Universal Clone Mode.
// Combines CloneWorkspace, CloneSourceImporter, permission audit, licence
// audit, and component catalog without modifying any original files.
// C++20, header-only, local-first.

#include "clone_component_catalog.hpp"
#include "clone_licence_notices.hpp"
#include "clone_permission_guard.hpp"
#include "clone_source_importer.hpp"
#include "clone_workspace.hpp"

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace mtb::clone {

enum class AnalysisStatus : std::uint8_t {
    Ready,
    PermissionDenied,
    ImportPlanInvalid,
    LicenceCheckFailed,
    EmptySelectionResult,
    WorkspaceTransitionFailed
};

struct ProjectAnalysisReport {
    AnalysisStatus status = AnalysisStatus::Ready;
    WorkspaceError workspace_error = WorkspaceError::None;
    CloneMediaCategory media_category = CloneMediaCategory::HybridProject;
    PermissionAuditReport permissions{};
    LicenceAuditReport licences{};
    ComponentCatalogResult catalog{};
    std::size_t total_imported_files = 0U;
    std::size_t selected_file_count = 0U;
    std::uint64_t total_imported_bytes = 0U;
    std::uint64_t selected_bytes = 0U;
    std::vector<std::string> findings{};

    [[nodiscard]] explicit operator bool() const noexcept
    {
        return status == AnalysisStatus::Ready &&
            workspace_error == WorkspaceError::None &&
            static_cast<bool>(permissions) &&
            static_cast<bool>(licences);
    }
};

class CloneProjectAnalyzer final {
public:
    [[nodiscard]] static ProjectAnalysisReport analyze(
        CloneWorkspace& workspace,
        const std::vector<ImportCandidate>& candidates,
        const std::span<const LicenceNoticeInput> licence_inputs = {},
        const PermissionAuditRequest* custom_permission_override = nullptr,
        const ImportPolicy& import_policy = {})
    {
        ProjectAnalysisReport report;

        ImportPolicy effective_policy = import_policy;
        effective_policy.require_authorisation = true;
        effective_policy.reject_symbolic_links = true;
        const ImportPlan plan = CloneSourceImporter::plan(
            candidates, effective_policy);
        if (!plan) {
            report.status = AnalysisStatus::ImportPlanInvalid;
            report.findings.push_back(
                "Import candidate planning failed before analysis.");
            return report;
        }

        report.total_imported_files = plan.files.size();
        report.total_imported_bytes = plan.total_bytes;

        PermissionAuditRequest perm_req;
        if (custom_permission_override != nullptr) {
            perm_req = *custom_permission_override;
        } else {
            perm_req.sources = workspace.sources();
            perm_req.clone_options = workspace.options();
            perm_req.import_policy = import_policy;
            perm_req.source_root_label = "source_readonly";
            perm_req.staging_root_label = "staging_isolated";
            perm_req.output_root_label = "output_cloned";
        }
        perm_req.sources = workspace.sources();
        perm_req.clone_options = workspace.options();
        perm_req.import_policy = effective_policy;
        perm_req.forbid_inplace_overwrite = true;
        perm_req.require_separate_staging_and_output = true;
        perm_req.import_candidates = candidates;

        report.permissions = ClonePermissionGuard::evaluate(perm_req);
        if (!report.permissions) {
            report.status = AnalysisStatus::PermissionDenied;
            report.findings = report.permissions.violations;
            return report;
        }

        report.licences = CloneLicenceNotices::compile_and_verify(
            workspace.sources(), plan, licence_inputs);
        if (!report.licences) {
            report.status = AnalysisStatus::LicenceCheckFailed;
            report.findings.push_back(
                "Required third-party licence or attribution notice is missing.");
            return report;
        }

        report.catalog = CloneComponentCatalog::build(plan, workspace.options());
        report.media_category = report.catalog.inferred_category;
        report.selected_file_count = report.catalog.selected_entries.size();
        report.selected_bytes = report.catalog.selected_total_bytes;

        if (report.selected_file_count == 0U) {
            report.status = AnalysisStatus::EmptySelectionResult;
            report.findings.push_back(
                "No imported files matched the selected clone components.");
            return report;
        }

        report.workspace_error = workspace.mark_analysed();
        if (report.workspace_error != WorkspaceError::None) {
            report.status = AnalysisStatus::WorkspaceTransitionFailed;
            report.findings.push_back(
                "Workspace refused mark_analysed transition.");
            return report;
        }

        report.status = AnalysisStatus::Ready;
        return report;
    }
};

} // namespace mtb::clone