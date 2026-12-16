#pragma once
#include "fps_player_controller.hpp"

#include <optional>
#include <string_view>

namespace mtb::fps {

enum class Playstyle : std::uint8_t { RetroArena, SciFiAction, ModernAction };
struct PlaystyleProfile {
    std::string_view display_name;
    ControllerTuning movement;
    ViewMode default_view;
};

// Original, editable starting values. Not compatibility IDs, game content,
// or measured settings from any existing game. Host stores custom tuning.
[[nodiscard]] inline std::optional<PlaystyleProfile> playstyle_profile(
    Playstyle style) noexcept {
    ControllerTuning tuning{};
    switch (style) {
    case Playstyle::RetroArena:
        tuning.walk_speed=6.0;
        tuning.sprint_speed=8.0;
        tuning.fov_degrees=90.0;
        return PlaystyleProfile{"Retro Arena",tuning,ViewMode::FirstPerson};
    case Playstyle::SciFiAction:
        tuning.walk_speed=4.5;
        tuning.sprint_speed=7.0;
        tuning.fov_degrees=80.0;
        return PlaystyleProfile{"Sci-Fi Action",tuning,ViewMode::FirstPerson};
    case Playstyle::ModernAction:
        tuning.walk_speed=3.5;
        tuning.sprint_speed=6.5;
        tuning.fov_degrees=75.0;
        return PlaystyleProfile{"Modern Action",tuning,ViewMode::FirstPerson};
    }
    return std::nullopt;
}

} // namespace mtb::fps
