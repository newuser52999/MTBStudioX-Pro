// Behavioural tests for the Universal Clone Mode permission guard
// (Core/clone_permission_guard.hpp) and project analyzer
// (Core/clone_project_analyzer.hpp). Pure policy: no files are touched.
#include "../Source/Core/clone_project_analyzer.hpp"

#include <cstdio>
#include <string>
#include <vector>

using namespace mtb::clone;

namespace {

int failures = 0;

void check(bool ok, int id, const char* what)
{
    if (!ok) {
        std::fprintf(stderr, "check %d failed: %s\n", id, what);
        ++failures;
    }
}

SourceItem source(const char* id, bool authorised = true, bool licence = false)
{
    SourceItem s;
    s.source_id = id;
    s.display_name = std::string("Source ") + id;
    s.media_type = "project";
    s.user_authorised = authorised;
    s.has_required_licence_notices = licence;
    return s;
}

ImportCandidate file(const char* path, std::uint64_t bytes = 100,
                     bool authorised = true, bool link = false)
{
    return ImportCandidate{path, bytes, authorised, link};
}

PermissionAuditRequest base_request()
{
    PermissionAuditRequest r;
    r.sources = {source("a")};
    r.clone_options.processing.mode = ProcessingMode::LocalNoAI;
    r.source_root_label = "C:/Projects/Game";
    r.staging_root_label = "C:/Clone/Staging";
    r.output_root_label = "C:/Clone/Output";
    return r;
}

PermissionAuditReport roots(const char* src, const char* stg, const char* out)
{
    auto r = base_request();
    r.source_root_label = src;
    r.staging_root_label = stg;
    r.output_root_label = out;
    return ClonePermissionGuard::evaluate(r);
}

CloneWorkspace workspace(ProcessingMode mode = ProcessingMode::LocalNoAI,
                         bool licence = false)
{
    CloneWorkspace ws;
    CloneOptions o;
    o.processing.mode = mode;
    o.processing.local_model_available = true;
    if (ws.configure(o) != WorkspaceError::None) std::abort();
    if (ws.add_source(source("a", true, licence)) != WorkspaceError::None) std::abort();
    return ws;
}

} // namespace

int main()
{
    // --- Permission guard -------------------------------------------------
    {
        const auto r = ClonePermissionGuard::evaluate(base_request());
        check(static_cast<bool>(r) && r.allowed, 1, "separate roots, authorised source: allowed");
        check(r.primary_denial == PermissionDenialReason::None, 2, "no denial reason");
        check(r.originals_preserved && !r.online_transfer_permitted, 3, "originals kept, nothing online");
        check(r.authorised_sources == 1 && r.violations.empty(), 4, "one authorised source");
    }
    {
        auto req = base_request();
        req.clone_options.delete_originals_after_success = true;
        const auto r = ClonePermissionGuard::evaluate(req);
        check(!r && r.primary_denial == PermissionDenialReason::OriginalsWouldBeModified, 5,
              "deleting originals is refused");
        check(!r.originals_preserved, 6, "report says originals would not be preserved");
    }
    // Overlapping roots, compared without case and with either separator.
    check(roots("C:\\Projects\\Game", "c:/projects/game/staging/", "C:/Out").primary_denial ==
              PermissionDenialReason::OriginalsWouldBeModified, 7, "staging inside source");
    check(!roots("C:/Src", "C:/Work", "C:/SRC/out"), 8, "output inside source");
    check(!roots("C:/Src", "C:/Work", "C:/Work"), 9, "staging equals output");
    check(!roots("C:/Src/Inner", "C:/Src", "C:/Out"), 10, "source inside staging");
    check(static_cast<bool>(roots("C:/Proj", "C:/Project", "C:/Projects")), 11,
          "sibling names sharing a prefix do not overlap");
    check(!roots("", "", ""), 12, "no roots at all is refused");
    check(!roots("C:/Src", "", "C:/Out"), 13, "missing staging root is refused");
    // A filesystem root contains everything under it.
    check(!roots("/", "/clone/staging", "/clone/out"), 14, "POSIX root contains staging");
    check(!roots("C:/", "C:/staging", "D:/out"), 15, "drive root contains staging");
    check(!roots("\\\\", "/clone/staging", "/clone/out"), 16, "separator-only root contains staging");
    // Dot segments and doubled separators name the same folder.
    check(!roots("C:/Src", "C:/Src/./staging", "C:/Out"), 17, "./ segment inside source");
    check(!roots("C:/Src", "C://Src//staging", "C:/Out"), 18, "doubled separators inside source");
    check(!roots("C:/Src", "C:/Other/../Src/staging", "C:/Out"), 19,
          ".. segment that lands inside source is refused");
    check(!roots("C:/Src/..", "C:/Work", "C:/Out"), 20, "a root ending in .. is refused");
    {
        auto req = base_request();
        req.require_separate_staging_and_output = false;
        req.staging_root_label = "C:/Clone";
        req.output_root_label = "C:/Clone";
        check(static_cast<bool>(ClonePermissionGuard::evaluate(req)), 21,
              "shared staging/output allowed when not required to be separate");
    }
    {
        auto req = base_request();
        req.clone_options.processing.mode = ProcessingMode::OnlineAI;
        auto r = ClonePermissionGuard::evaluate(req);
        check(!r && r.primary_denial == PermissionDenialReason::OnlineProcessingNotApproved, 22,
              "online AI without approval refused");
        check(!r.online_transfer_permitted, 23, "no online transfer without approval");
        req.clone_options.processing.online_approved = true;
        r = ClonePermissionGuard::evaluate(req);
        check(static_cast<bool>(r) && r.online_transfer_permitted, 24, "approved online AI allowed");
    }
    {
        auto req = base_request();
        req.clone_options.processing.mode = ProcessingMode::HybridAI;
        req.clone_options.processing.online_approved = true;
        req.clone_options.processing.local_model_available = false;
        const auto r = ClonePermissionGuard::evaluate(req);
        check(!r && r.primary_denial == PermissionDenialReason::LocalModelUnavailable, 25,
              "hybrid without a local model refused");
        check(!r.online_transfer_permitted, 26, "a refused request never permits online transfer");
    }
    {
        auto req = base_request();
        req.clone_options.processing.mode = ProcessingMode::LocalAI;
        check(ClonePermissionGuard::evaluate(req).primary_denial ==
                  PermissionDenialReason::LocalModelUnavailable, 27, "local AI needs a model");
    }
    {
        auto req = base_request();
        req.sources.clear();
        check(ClonePermissionGuard::evaluate(req).primary_denial ==
                  PermissionDenialReason::MissingOwnershipOrRightDeclaration, 28, "no sources refused");
        req.sources = {source("a"), source("b", false)};
        const auto r = ClonePermissionGuard::evaluate(req);
        check(r.primary_denial == PermissionDenialReason::SourceNotAuthorised, 29,
              "unauthorised source is the primary reason");
        check(r.authorised_sources == 1 && r.violations.size() == 2, 30,
              "unauthorised source also fails the declaration check");
        auto unnamed = source("c");
        unnamed.display_name.clear();
        req.sources = {unnamed};
        check(!ClonePermissionGuard::evaluate(req), 31, "a source without a name is not authorised");
    }
    {
        auto req = base_request();
        req.import_policy.reject_symbolic_links = false;   // caller cannot relax this
        req.import_candidates = {file("src/main.cpp"), file("link.cpp", 1, true, true)};
        check(ClonePermissionGuard::evaluate(req).primary_denial ==
                  PermissionDenialReason::SymbolicLinkDisallowed, 32, "symbolic link candidate refused");
        req.import_policy.require_authorisation = false;   // nor this
        req.import_candidates = {file("src/main.cpp", 1, false)};
        check(ClonePermissionGuard::evaluate(req).primary_denial ==
                  PermissionDenialReason::SourceNotAuthorised, 33, "unauthorised candidate refused");
        req.import_candidates = {file("../outside.cpp")};
        check(ClonePermissionGuard::evaluate(req).primary_denial ==
                  PermissionDenialReason::UnsafeStagingPath, 34, "traversal candidate refused");
        req.import_candidates = {file("C:/abs.cpp")};
        check(!ClonePermissionGuard::evaluate(req), 35, "absolute candidate refused");
        req.import_candidates = {file("a/b.cpp"), file("A\\B.cpp")};
        check(!ClonePermissionGuard::evaluate(req), 36, "case/separator duplicate refused");
    }
    {
        auto req = base_request();
        req.sources = {source("a", true, true)};
        const auto r = ClonePermissionGuard::evaluate(req);
        check(static_cast<bool>(r) && r.licence_flagged_sources == 1 && r.warnings.size() == 1, 37,
              "licence-flagged source allowed with a warning");
    }
    {
        CloneWorkspace ws;
        check(ClonePermissionGuard::workspace_preserves_originals(ws), 38,
              "workspace never deletes originals");
    }

    // --- Project analyzer --------------------------------------------------
    const std::vector<ImportCandidate> project = {
        file("src/player.cpp", 1000), file("src/physics/solver.cpp", 2000),
        file("models/hero.fbx", 5000), file("audio/jump.wav", 300),
        file("third_party/LICENSE", 50)};
    const LicenceNoticeInput licence_notice{"a", "third_party/LICENSE", "MIT", "Example",
                                            "Permission is hereby granted...", true};
    {
        auto ws = workspace();
        const auto r = CloneProjectAnalyzer::analyze(ws, project, {&licence_notice, 1});
        check(static_cast<bool>(r) && r.status == AnalysisStatus::Ready, 39, "whole project analyses");
        check(r.total_imported_files == 5 && r.total_imported_bytes == 8350, 40, "import totals");
        check(r.selected_file_count == 5 && r.selected_bytes == 8350, 41, "whole project selects all");
        check(r.licences.status == LicenceStatus::NoticesPreserved &&
                  r.licences.retained_notice_count == 1 &&
                  r.licences.compiled_notice_bundle.find("SPDX: MIT") != std::string::npos, 42,
              "licence notice kept in the bundle");
        check(ws.snapshot().state == WorkspaceState::Analysed, 43, "workspace moved to Analysed");
        const auto again = CloneProjectAnalyzer::analyze(ws, project, {&licence_notice, 1});
        check(again.status == AnalysisStatus::WorkspaceTransitionFailed && !again, 44,
              "a second analysis of the same workspace is refused");
    }
    {
        auto ws = workspace();
        const auto r = CloneProjectAnalyzer::analyze(ws, project);
        check(r.status == AnalysisStatus::LicenceCheckFailed && !r, 45, "missing LICENSE notice refused");
        check(ws.snapshot().state == WorkspaceState::Imported, 46, "workspace unchanged on refusal");
    }
    {
        auto ws = workspace();
        LicenceNoticeInput blank = licence_notice;
        blank.notice_text = " \r\n\t ";
        const auto r = CloneProjectAnalyzer::analyze(ws, project, {&blank, 1});
        check(r.status == AnalysisStatus::LicenceCheckFailed &&
                  r.licences.status == LicenceStatus::EmptyNoticeText, 47,
              "whitespace-only notice text is not a notice");
        check(ws.snapshot().state == WorkspaceState::Imported, 48, "workspace unchanged");
    }
    {
        // The detected LICENSE is matched however the path is spelled.
        auto ws = workspace();
        const std::vector<ImportCandidate> windows_paths = {
            file("src\\player.cpp", 10), file("Third_Party\\License", 5)};
        LicenceNoticeInput n = licence_notice;
        n.source_path = "third_party/LICENSE";
        const auto r = CloneProjectAnalyzer::analyze(ws, windows_paths, {&n, 1});
        check(r.status == AnalysisStatus::Ready, 49, "notice path matched across case and separators");
    }
    {
        auto ws = workspace(ProcessingMode::LocalNoAI, true);
        const std::vector<ImportCandidate> code = {file("src/a.cpp")};
        check(CloneProjectAnalyzer::analyze(ws, code).status == AnalysisStatus::LicenceCheckFailed, 50,
              "a source declaring notices needs one supplied");
        LicenceNoticeInput n{"a", "", "Apache-2.0", "Example", "Licensed under Apache 2.0", true};
        check(CloneProjectAnalyzer::analyze(ws, code, {&n, 1}).status == AnalysisStatus::Ready, 51,
              "supplied notice satisfies the source");
    }
    {
        auto ws = workspace();
        const std::vector<ImportCandidate> linked = {file("src/a.cpp"), file("b.cpp", 1, true, true)};
        const auto r = CloneProjectAnalyzer::analyze(ws, linked);
        check(r.status == AnalysisStatus::ImportPlanInvalid && !r, 52, "symbolic link stops the analysis");
        check(ws.snapshot().state == WorkspaceState::Imported, 53, "workspace unchanged");
        check(CloneProjectAnalyzer::analyze(ws, {}).status == AnalysisStatus::ImportPlanInvalid, 54,
              "empty batch refused");
        ImportPolicy loose;
        loose.require_authorisation = false;
        check(CloneProjectAnalyzer::analyze(ws, {file("a.cpp", 1, false)}, {}, nullptr, loose).status ==
                  AnalysisStatus::ImportPlanInvalid, 55, "caller cannot waive authorisation");
    }
    {
        CloneWorkspace ws;
        CloneOptions o;
        o.processing.mode = ProcessingMode::LocalNoAI;
        o.delete_originals_after_success = true;
        check(ws.configure(o) == WorkspaceError::None, 56, "workspace accepts the option");
        check(ws.add_source(source("a")) == WorkspaceError::None, 57, "source added");
        const auto r = CloneProjectAnalyzer::analyze(ws, {file("src/a.cpp")});
        check(r.status == AnalysisStatus::PermissionDenied &&
                  r.permissions.primary_denial == PermissionDenialReason::OriginalsWouldBeModified, 58,
              "analysis refuses a plan that deletes originals");
        check(!r.findings.empty() && ws.snapshot().state == WorkspaceState::Imported, 59,
              "findings reported, workspace unchanged");
    }
    {
        auto ws = workspace();
        PermissionAuditRequest override_req;
        override_req.source_root_label = "D:/Game";
        override_req.staging_root_label = "D:/Game/clone";
        override_req.output_root_label = "D:/Out";
        override_req.forbid_inplace_overwrite = false;          // analyzer forces it back on
        override_req.require_separate_staging_and_output = false;
        const auto r = CloneProjectAnalyzer::analyze(ws, {file("src/a.cpp")}, {}, &override_req);
        check(r.status == AnalysisStatus::PermissionDenied, 60,
              "override roots still checked, protections cannot be waived");
        override_req.staging_root_label = "E:/clone";
        check(CloneProjectAnalyzer::analyze(ws, {file("src/a.cpp")}, {}, &override_req).status ==
                  AnalysisStatus::Ready, 61, "separate override roots allowed");
    }
    {
        CloneWorkspace ws;
        CloneOptions o;
        o.processing.mode = ProcessingMode::LocalNoAI;
        o.scope = CloneScope::SelectedComponents;
        o.selected_components = {Component::Sounds};
        check(ws.configure(o) == WorkspaceError::None, 62, "selected components configured");
        check(ws.add_source(source("a")) == WorkspaceError::None, 63, "source added");
        const auto none = CloneProjectAnalyzer::analyze(ws, {file("src/a.cpp"), file("models/m.fbx")});
        check(none.status == AnalysisStatus::EmptySelectionResult && none.selected_file_count == 0, 64,
              "nothing matching the selection is refused");
        check(ws.snapshot().state == WorkspaceState::Imported, 65, "workspace unchanged");
        const auto some = CloneProjectAnalyzer::analyze(ws, {file("src/a.cpp"), file("sfx/hit.wav", 40)});
        check(some.status == AnalysisStatus::Ready && some.selected_file_count == 1 &&
                  some.selected_bytes == 40 && some.total_imported_files == 2, 66,
              "only the selected component is counted");
    }
    {
        CloneWorkspace ws;   // never configured
        check(ws.add_source(source("a")) == WorkspaceError::None, 67, "source added");
        // Default options are LocalAI without a model: the guard refuses first.
        const auto unconfigured = CloneProjectAnalyzer::analyze(ws, {file("src/a.cpp")});
        check(!unconfigured && unconfigured.status == AnalysisStatus::PermissionDenied &&
                  ws.snapshot().state == WorkspaceState::Imported, 68, "unconfigured workspace refused");
        auto ai = workspace(ProcessingMode::LocalAI);   // no prompt
        const auto r = CloneProjectAnalyzer::analyze(ai, {file("src/a.cpp")});
        check(r.status == AnalysisStatus::WorkspaceTransitionFailed &&
                  r.workspace_error == WorkspaceError::MissingPrompt && !r, 69,
              "AI mode without a prompt refused");
        check(ai.set_prompt("Make it a racing game") == WorkspaceError::None, 70, "prompt set");
        check(CloneProjectAnalyzer::analyze(ai, {file("src/a.cpp")}).status == AnalysisStatus::Ready, 71,
              "AI mode with a prompt analyses");
    }
    {
        auto ws = workspace(ProcessingMode::Manual);
        const auto r = CloneProjectAnalyzer::analyze(ws, {file("src/a.cpp")});
        check(r.status == AnalysisStatus::Ready && !r.permissions.online_transfer_permitted, 72,
              "manual mode needs no prompt and sends nothing online");
    }

    if (failures) {
        std::fprintf(stderr, "%d check(s) failed\n", failures);
        return 1;
    }
    std::puts("clone_project_analyzer_test: all checks passed");
    return 0;
}
