#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace mtb::clone {

enum class ProcessingMode : std::uint8_t {
    LocalNoAI,
    LocalAI,
    OnlineAI,
    HybridAI,
    Manual
};

enum class CloneScope : std::uint8_t {
    WholeProject,
    SelectedComponents
};

enum class Component : std::uint8_t {
    Code,
    Models3D,
    Stages,
    Movements,
    Textures,
    Voices,
    Gui,
    GameMechanics,
    Sounds,
    Movies,
    Lighting,
    Physics
};

enum class WorkspaceState : std::uint8_t {
    Empty,
    Imported,
    Analysed,
    Planned,
    Transforming,
    Validating,
    Completed,
    Failed
};

enum class WorkspaceError : std::uint8_t {
    None,
    InvalidMode,
    OnlineApprovalRequired,
    MissingPrompt,
    MissingSelection,
    InvalidTransition,
    ValidationFailed,
    SourceNotAuthorised
};

struct ProcessingPolicy {
    ProcessingMode mode = ProcessingMode::LocalAI;
    bool online_approved = false;
    bool local_model_available = false;
};

struct SourceItem {
    std::string source_id;
    std::string display_name;
    std::string media_type;
    bool user_authorised = false;
    bool has_required_licence_notices = false;
};

struct CloneOptions {
    CloneScope scope = CloneScope::WholeProject;
    std::vector<Component> selected_components;
    ProcessingPolicy processing{};
    std::string prompt;
    bool cleanup_temporary_sources = true;
    bool delete_originals_after_success = false;
    bool original_deletion_confirmed = false;
};

struct CloneProjectMetadata {
    std::string project_id;
    std::string project_name;
    std::string native_format = "mtb";
    std::uint32_t format_version = 1U;
    bool contains_required_third_party_notices = false;
};

struct WorkspaceSnapshot {
    WorkspaceState state = WorkspaceState::Empty;
    WorkspaceError last_error = WorkspaceError::None;
    std::size_t source_count = 0U;
    std::size_t selected_component_count = 0U;
    bool temporary_cleanup_pending = false;
    bool originals_preserved = true;
};

class CloneWorkspace final {
public:
    [[nodiscard]] WorkspaceError configure(CloneOptions options)
    {
        if (options.prompt.size() > maximum_prompt_bytes) {
            return set_error(WorkspaceError::MissingPrompt);
        }
        if (!valid_mode(options.processing.mode)) {
            return set_error(WorkspaceError::InvalidMode);
        }
        if (uses_online(options.processing.mode) &&
            !options.processing.online_approved) {
            return set_error(WorkspaceError::OnlineApprovalRequired);
        }
        if (options.scope == CloneScope::SelectedComponents &&
            options.selected_components.empty()) {
            return set_error(WorkspaceError::MissingSelection);
        }
        if (options.scope == CloneScope::WholeProject) {
            options.selected_components = all_components();
        }
        if (options.processing.mode == ProcessingMode::LocalAI &&
            !options.processing.local_model_available) {
            return set_error(WorkspaceError::InvalidMode);
        }
        if (options.processing.mode == ProcessingMode::HybridAI &&
            !options.processing.local_model_available) {
            return set_error(WorkspaceError::InvalidMode);
        }

        deduplicate(options.selected_components);
        options_ = std::move(options);
        configured_ = true;
        last_error_ = WorkspaceError::None;
        return WorkspaceError::None;
    }

    [[nodiscard]] WorkspaceError set_prompt(std::string prompt)
    {
        if (prompt.size() > maximum_prompt_bytes) {
            return set_error(WorkspaceError::MissingPrompt);
        }
        options_.prompt = std::move(prompt);
        return WorkspaceError::None;
    }

    [[nodiscard]] WorkspaceError add_source(SourceItem source)
    {
        if (state_ != WorkspaceState::Empty &&
            state_ != WorkspaceState::Imported) {
            return set_error(WorkspaceError::InvalidTransition);
        }
        if (!source.user_authorised) {
            return set_error(WorkspaceError::SourceNotAuthorised);
        }
        if (source.source_id.empty() || source.display_name.empty()) {
            return set_error(WorkspaceError::SourceNotAuthorised);
        }
        const auto duplicate = std::find_if(
            sources_.begin(), sources_.end(),
            [&](const SourceItem& item) {
                return item.source_id == source.source_id;
            });
        if (duplicate != sources_.end()) {
            return set_error(WorkspaceError::SourceNotAuthorised);
        }
        sources_.push_back(std::move(source));
        state_ = WorkspaceState::Imported;
        last_error_ = WorkspaceError::None;
        return WorkspaceError::None;
    }

    [[nodiscard]] WorkspaceError mark_analysed()
    {
        if (!configured_ || state_ != WorkspaceState::Imported ||
            sources_.empty()) {
            return set_error(WorkspaceError::InvalidTransition);
        }
        if (options_.prompt.empty() &&
            options_.processing.mode != ProcessingMode::LocalNoAI &&
            options_.processing.mode != ProcessingMode::Manual) {
            return set_error(WorkspaceError::MissingPrompt);
        }
        state_ = WorkspaceState::Analysed;
        last_error_ = WorkspaceError::None;
        return WorkspaceError::None;
    }

    [[nodiscard]] WorkspaceError mark_planned()
    {
        if (state_ != WorkspaceState::Analysed) {
            return set_error(WorkspaceError::InvalidTransition);
        }
        state_ = WorkspaceState::Planned;
        return WorkspaceError::None;
    }

    [[nodiscard]] WorkspaceError begin_transform()
    {
        if (state_ != WorkspaceState::Planned) {
            return set_error(WorkspaceError::InvalidTransition);
        }
        state_ = WorkspaceState::Transforming;
        return WorkspaceError::None;
    }

    [[nodiscard]] WorkspaceError begin_validation()
    {
        if (state_ != WorkspaceState::Transforming) {
            return set_error(WorkspaceError::InvalidTransition);
        }
        state_ = WorkspaceState::Validating;
        return WorkspaceError::None;
    }

    [[nodiscard]] WorkspaceError complete_validation(
        bool validation_passed,
        bool required_notices_preserved)
    {
        if (state_ != WorkspaceState::Validating) {
            return set_error(WorkspaceError::InvalidTransition);
        }
        if (!validation_passed || !required_notices_preserved) {
            state_ = WorkspaceState::Failed;
            return set_error(WorkspaceError::ValidationFailed);
        }
        state_ = WorkspaceState::Completed;
        last_error_ = WorkspaceError::None;
        return WorkspaceError::None;
    }

    [[nodiscard]] bool should_cleanup_temporary_sources() const noexcept
    {
        return state_ == WorkspaceState::Completed &&
               options_.cleanup_temporary_sources;
    }

    [[nodiscard]] bool may_delete_originals() const noexcept
    {
        // Destructive deletion is deliberately not performed by this Core
        // coordinator. A separate UI flow must obtain fresh confirmation.
        return false;
    }

    [[nodiscard]] const CloneOptions& options() const noexcept
    {
        return options_;
    }

    [[nodiscard]] const std::vector<SourceItem>& sources() const noexcept
    {
        return sources_;
    }

    [[nodiscard]] WorkspaceSnapshot snapshot() const noexcept
    {
        return {state_, last_error_, sources_.size(),
                options_.selected_components.size(),
                should_cleanup_temporary_sources(), true};
    }

    static constexpr std::size_t maximum_prompt_bytes = 16U * 1024U;

private:
    [[nodiscard]] static bool valid_mode(ProcessingMode mode) noexcept
    {
        return static_cast<std::uint8_t>(mode) <=
               static_cast<std::uint8_t>(ProcessingMode::Manual);
    }

    [[nodiscard]] static bool uses_online(ProcessingMode mode) noexcept
    {
        return mode == ProcessingMode::OnlineAI ||
               mode == ProcessingMode::HybridAI;
    }

    [[nodiscard]] static std::vector<Component> all_components()
    {
        return {Component::Code, Component::Models3D, Component::Stages,
                Component::Movements, Component::Textures, Component::Voices,
                Component::Gui, Component::GameMechanics, Component::Sounds,
                Component::Movies, Component::Lighting, Component::Physics};
    }

    static void deduplicate(std::vector<Component>& components)
    {
        std::sort(components.begin(), components.end(),
                  [](Component lhs, Component rhs) {
                      return static_cast<std::uint8_t>(lhs) <
                             static_cast<std::uint8_t>(rhs);
                  });
        components.erase(std::unique(components.begin(), components.end()),
                         components.end());
    }

    [[nodiscard]] WorkspaceError set_error(WorkspaceError error) noexcept
    {
        last_error_ = error;
        return error;
    }

    CloneOptions options_{};
    std::vector<SourceItem> sources_{};
    WorkspaceState state_ = WorkspaceState::Empty;
    WorkspaceError last_error_ = WorkspaceError::None;
    bool configured_ = false;
};

[[nodiscard]] inline std::string_view component_name(Component component) noexcept
{
    switch (component) {
    case Component::Code: return "Code";
    case Component::Models3D: return "3D models";
    case Component::Stages: return "Stages";
    case Component::Movements: return "Movements";
    case Component::Textures: return "Textures";
    case Component::Voices: return "Voices";
    case Component::Gui: return "GUI";
    case Component::GameMechanics: return "Game mechanics";
    case Component::Sounds: return "Sounds";
    case Component::Movies: return "Movies";
    case Component::Lighting: return "Lighting";
    case Component::Physics: return "Physics";
    }
    return "Unknown";
}

} // namespace mtb::clone
