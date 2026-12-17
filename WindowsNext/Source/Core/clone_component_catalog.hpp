#pragma once

// Component & target-domain classification catalog for Universal Clone Mode.
// Maps imported files across games, 3D models, stages, animation, movies, audio,
// and simulations into mtb::clone::Component groups.
// C++20, header-only, local-first.

#include "clone_source_importer.hpp"
#include "clone_workspace.hpp"

#include <algorithm>
#include <array>
#include <initializer_list>
#include "clone_licence_notices.hpp"
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace mtb::clone {

enum class CloneMediaCategory : std::uint8_t {
    Game,
    ThreeDModels,
    Stages,
    Animation,
    Movies,
    Audio,
    Simulation,
    HybridProject
};

[[nodiscard]] constexpr std::string_view clone_media_category_name(
    const CloneMediaCategory category) noexcept
{
    switch (category) {
    case CloneMediaCategory::Game:
        return "Game";
    case CloneMediaCategory::ThreeDModels:
        return "3DModels";
    case CloneMediaCategory::Stages:
        return "Stages";
    case CloneMediaCategory::Animation:
        return "Animation";
    case CloneMediaCategory::Movies:
        return "Movies";
    case CloneMediaCategory::Audio:
        return "Audio";
    case CloneMediaCategory::Simulation:
        return "Simulation";
    case CloneMediaCategory::HybridProject:
        return "HybridProject";
    }
    return "Unknown";
}

struct ComponentMappingEntry {
    ImportedFile file{};
    Component primary_component = Component::Code;
    bool is_licence_or_metadata = false;
    bool selected_by_scope = true;
};

struct ComponentBucketSummary {
    Component component = Component::Code;
    std::size_t file_count = 0U;
    std::uint64_t total_bytes = 0U;
};

struct ComponentCatalogResult {
    CloneMediaCategory inferred_category = CloneMediaCategory::HybridProject;
    std::vector<ComponentMappingEntry> entries{};
    std::vector<ComponentMappingEntry> selected_entries{};
    std::array<ComponentBucketSummary, 12U> buckets{};
    std::uint64_t selected_total_bytes = 0U;
};

class CloneComponentCatalog final {
public:
    [[nodiscard]] static Component classify_component(
        const ImportedFile& file)
    {
        const std::string lower = to_lower(file.relative_path);

        if (file.kind == ImportedFileKind::SourceCode) {
            if (contains_any(lower, {"physics", "rigidbody", "collision", "solver", "fluid"})) {
                return Component::Physics;
            }
            if (contains_any(lower, {"mechanics", "combat", "gameplay", "rules", "inventory"})) {
                return Component::GameMechanics;
            }
            if (contains_any(lower, {"ui/", "gui/", "hud", "menu", "widget"})) {
                return Component::Gui;
            }
            if (contains_any(lower, {"light", "shadow", "shader", "hlsl", "glsl"})) {
                return Component::Lighting;
            }
            return Component::Code;
        }
        if (file.kind == ImportedFileKind::ThreeDModel) {
            if (contains_any(lower, {"stage", "arena", "level", "world", "terrain"})) {
                return Component::Stages;
            }
            return Component::Models3D;
        }
        if (file.kind == ImportedFileKind::StageOrImage) {
            if (contains_any(lower, {"stage", "level", "map", "terrain", "scene", "arena"})) {
                return Component::Stages;
            }
            if (contains_any(lower, {"ui", "gui", "hud", "icon", "button", "font"})) {
                return Component::Gui;
            }
            if (contains_any(lower, {"light", "lightmap", "hdri", "env", "sky"})) {
                return Component::Lighting;
            }
            return Component::Textures;
        }
        if (file.kind == ImportedFileKind::Animation) {
            return Component::Movements;
        }
        if (file.kind == ImportedFileKind::Video) {
            return Component::Movies;
        }
        if (file.kind == ImportedFileKind::Audio) {
            if (contains_any(lower, {"voice", "dialogue", "dialog", "speech", "narration", "vocal"})) {
                return Component::Voices;
            }
            return Component::Sounds;
        }
        if (file.kind == ImportedFileKind::Document) {
            if (contains_any(lower, {"physics", "sim", "gravity", "mass", "collider"})) {
                return Component::Physics;
            }
            if (contains_any(lower, {"light", "exposure", "lut"})) {
                return Component::Lighting;
            }
            if (contains_any(lower, {"ui", "gui", "layout"})) {
                return Component::Gui;
            }
            if (contains_any(lower, {"mechanics", "balance", "damage", "quest"})) {
                return Component::GameMechanics;
            }
            if (contains_any(lower, {"stage", "scene", "level"})) {
                return Component::Stages;
            }
        }
        return Component::Code;
    }

    [[nodiscard]] static ComponentCatalogResult build(
        const ImportPlan& plan,
        const CloneOptions& options)
    {
        ComponentCatalogResult res;
        for (std::size_t i = 0U; i < res.buckets.size(); ++i) {
            res.buckets[i].component = static_cast<Component>(i);
        }

        res.entries.reserve(plan.files.size());
        for (const auto& file : plan.files) {
            const Component comp = classify_component(file);
            const bool selected = is_component_selected(comp, options);
            const bool meta_flag = is_metadata_or_notice(file.relative_path);

            ComponentMappingEntry entry{file, comp, meta_flag, selected || meta_flag};
            res.entries.push_back(entry);

            const auto idx = static_cast<std::size_t>(comp);
            if (idx < res.buckets.size()) {
                ++res.buckets[idx].file_count;
                res.buckets[idx].total_bytes += file.size_bytes;
            }

            if (selected || meta_flag) {
                res.selected_entries.push_back(entry);
                res.selected_total_bytes += file.size_bytes;
            }
        }

        res.inferred_category = infer_media_category(res.buckets);
        return res;
    }

    [[nodiscard]] static bool is_component_selected(
        const Component component,
        const CloneOptions& options) noexcept
    {
        if (options.scope == CloneScope::WholeProject) {
            return true;
        }
        return std::find(
            options.selected_components.begin(),
            options.selected_components.end(),
            component) != options.selected_components.end();
    }

    [[nodiscard]] static CloneMediaCategory infer_media_category(
        const std::array<ComponentBucketSummary, 12U>& buckets) noexcept
    {
        const auto count_of = [&](const Component c) -> std::size_t {
            return buckets[static_cast<std::size_t>(c)].file_count;
        };

        const std::size_t code = count_of(Component::Code);
        const std::size_t mechanics = count_of(Component::GameMechanics);
        const std::size_t physics = count_of(Component::Physics);
        const std::size_t models = count_of(Component::Models3D);
        const std::size_t stages = count_of(Component::Stages);
        const std::size_t movements = count_of(Component::Movements);
        const std::size_t movies = count_of(Component::Movies);
        const std::size_t audio = count_of(Component::Voices) +
            count_of(Component::Sounds);

        const int active_pillars =
            ((code + mechanics) > 0U ? 1 : 0) +
            (models > 0U ? 1 : 0) +
            (stages > 0U ? 1 : 0) +
            (movements > 0U ? 1 : 0) +
            (movies > 0U ? 1 : 0) +
            (audio > 0U ? 1 : 0) +
            (physics > 0U ? 1 : 0);

        if (active_pillars >= 3) {
            if (mechanics > 0U && code > 0U) {
                return CloneMediaCategory::Game;
            }
            return CloneMediaCategory::HybridProject;
        }
        if (mechanics > 0U || (code > 0U && count_of(Component::Gui) > 0U)) {
            return CloneMediaCategory::Game;
        }
        if (physics > 0U && movies == 0U && mechanics == 0U) {
            return CloneMediaCategory::Simulation;
        }
        if (movies > 0U && models == 0U && code == 0U) {
            return CloneMediaCategory::Movies;
        }
        if (audio > 0U && models == 0U && movies == 0U && code == 0U) {
            return CloneMediaCategory::Audio;
        }
        if (movements > 0U && movies == 0U && mechanics == 0U) {
            return CloneMediaCategory::Animation;
        }
        if (stages > 0U && models == 0U && code == 0U) {
            return CloneMediaCategory::Stages;
        }
        if (models > 0U && code == 0U && movies == 0U) {
            return CloneMediaCategory::ThreeDModels;
        }
        return CloneMediaCategory::HybridProject;
    }

private:
    [[nodiscard]] static std::string to_lower(const std::string_view input)
    {
        std::string out;
        out.reserve(input.size());
        for (const char ch : input) {
            const char c = (ch == '\\') ? '/' : ch;
            out.push_back(static_cast<char>(
                std::tolower(static_cast<unsigned char>(c))));
        }
        return out;
    }

    [[nodiscard]] static bool contains_any(
        const std::string_view haystack,
        std::initializer_list<std::string_view> needles) noexcept
    {
        for (const auto needle : needles) {
            if (haystack.find(needle) != std::string_view::npos) {
                return true;
            }
        }
        return false;
    }

    [[nodiscard]] static bool is_metadata_or_notice(
        const std::string_view relative_path)
    {
        const std::string lower = to_lower(relative_path);
        return CloneLicenceNotices::is_licence_document_path(lower);
    }
};

} // namespace mtb::clone