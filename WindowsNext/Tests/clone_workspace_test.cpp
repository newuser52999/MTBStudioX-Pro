#include "../Source/Core/clone_workspace.hpp"
#include "../Source/Core/clone_display_name.hpp"
#include "../Source/Core/clone_folder_layout.hpp"

#include <string_view>

#include <cassert>

using namespace mtb::clone;

static_assert(std::string_view(studio_display_name) == "Studio ReCreate");
static_assert(std::wstring_view(studio_display_name_wide) == L"Studio ReCreate");

int main()
{
    const CloneFolderLayout layout(std::filesystem::current_path());
    if (layout.source_data().parent_path().filename() != "CloneMode" ||
        layout.new_clone().filename() != "NewClone") return 6;

    CloneWorkspace workspace;
    CloneOptions options;
    options.scope = CloneScope::WholeProject;
    options.processing.mode = ProcessingMode::LocalAI;
    options.processing.local_model_available = true;
    options.prompt = "Create a new game with redesigned assets";
    assert(workspace.configure(options) == WorkspaceError::None);
    assert(workspace.options().selected_components.size() == 12U);

    assert(workspace.add_source(
        {"src-1", "game-project.zip", "archive", true, true}) ==
        WorkspaceError::None);
    assert(workspace.add_source(
        {"src-2", "reference-stage.png", "image", true, false}) ==
        WorkspaceError::None);
    assert(workspace.add_source(
        {"src-3", "unapproved.bin", "binary", false, false}) ==
        WorkspaceError::SourceNotAuthorised);
    assert(workspace.mark_analysed() == WorkspaceError::None);
    assert(workspace.mark_planned() == WorkspaceError::None);
    assert(workspace.begin_transform() == WorkspaceError::None);
    assert(workspace.begin_validation() == WorkspaceError::None);
    assert(!workspace.should_cleanup_temporary_sources());
    assert(workspace.complete_validation(true, true) == WorkspaceError::None);
    assert(workspace.should_cleanup_temporary_sources());
    assert(!workspace.may_delete_originals());
    assert(workspace.snapshot().originals_preserved);
    assert(workspace.snapshot().source_count == 2U);
    assert(workspace.snapshot().temporary_cleanup_pending);
    CloneProjectMetadata metadata;
    metadata.project_id = "project-001";
    metadata.project_name = "New MTB Project";
    assert(metadata.native_format == "mtb");
    assert(metadata.format_version == 1U);

    CloneWorkspace notice_failure;
    CloneOptions notice_options;
    notice_options.processing.mode = ProcessingMode::LocalNoAI;
    assert(notice_failure.configure(notice_options) == WorkspaceError::None);
    assert(notice_failure.add_source(
        {"notice-1", "licensed-pack.zip", "archive", true, true}) ==
        WorkspaceError::None);
    assert(notice_failure.mark_analysed() == WorkspaceError::None);
    assert(notice_failure.mark_planned() == WorkspaceError::None);
    assert(notice_failure.begin_transform() == WorkspaceError::None);
    assert(notice_failure.begin_validation() == WorkspaceError::None);
    assert(notice_failure.complete_validation(true, false) ==
           WorkspaceError::ValidationFailed);
    assert(!notice_failure.should_cleanup_temporary_sources());

    CloneWorkspace online;
    CloneOptions online_options;
    online_options.scope = CloneScope::SelectedComponents;
    online_options.selected_components = {
        Component::Models3D, Component::Stages, Component::Models3D};
    online_options.processing.mode = ProcessingMode::OnlineAI;
    online_options.processing.online_approved = false;
    online_options.prompt = "Redesign selected content";
    assert(online.configure(online_options) ==
           WorkspaceError::OnlineApprovalRequired);
    online_options.processing.online_approved = true;
    assert(online.configure(online_options) == WorkspaceError::None);
    assert(online.options().selected_components.size() == 2U);

    CloneWorkspace manual;
    CloneOptions manual_options;
    manual_options.scope = CloneScope::SelectedComponents;
    manual_options.selected_components = {Component::Code};
    manual_options.processing.mode = ProcessingMode::Manual;
    assert(manual.configure(manual_options) == WorkspaceError::None);
    assert(manual.add_source(
        {"manual-1", "source.cpp", "text", true, false}) ==
        WorkspaceError::None);
    assert(manual.mark_analysed() == WorkspaceError::None);
    assert(manual.mark_planned() == WorkspaceError::None);
    assert(manual.begin_transform() == WorkspaceError::None);
    assert(manual.begin_validation() == WorkspaceError::None);
    assert(manual.complete_validation(false, true) ==
           WorkspaceError::ValidationFailed);
    assert(manual.snapshot().state == WorkspaceState::Failed);
    assert(!manual.should_cleanup_temporary_sources());

    CloneWorkspace missing_prompt;
    CloneOptions prompt_options;
    prompt_options.processing.mode = ProcessingMode::LocalAI;
    prompt_options.processing.local_model_available = true;
    assert(missing_prompt.configure(prompt_options) == WorkspaceError::None);
    assert(missing_prompt.add_source(
        {"p-1", "input", "archive", true, false}) == WorkspaceError::None);
    assert(missing_prompt.mark_analysed() == WorkspaceError::MissingPrompt);

    CloneWorkspace missing_model;
    CloneOptions model_options;
    model_options.processing.mode = ProcessingMode::LocalAI;
    model_options.prompt = "test";
    assert(missing_model.configure(model_options) == WorkspaceError::InvalidMode);

    // Prompt limits must hold in both configuration and subsequent edits.
    CloneWorkspace bounded;
    CloneOptions bounded_options;
    bounded_options.processing.mode = ProcessingMode::LocalNoAI;
    bounded_options.prompt.assign(CloneWorkspace::maximum_prompt_bytes, 'x');
    if (bounded.configure(bounded_options) != WorkspaceError::None) return 1;
    bounded_options.prompt.push_back('x');
    if (bounded.configure(bounded_options) != WorkspaceError::MissingPrompt) return 2;
    if (bounded.options().prompt.size() != CloneWorkspace::maximum_prompt_bytes) return 3;
    if (bounded.set_prompt(bounded_options.prompt) != WorkspaceError::MissingPrompt) return 4;
    if (bounded.options().prompt.size() != CloneWorkspace::maximum_prompt_bytes) return 5;

    return 0;
}
