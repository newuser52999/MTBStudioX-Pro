#pragma once
#include "fps_movement_provider.hpp"

namespace mtb::fps {

struct CameraClearanceTuning {
    double radius = 0.2;
    double surface_margin = 0.1;
    [[nodiscard]] bool valid() const noexcept {
        return std::isfinite(radius) && radius >= 0.01 && radius <= 2.0 &&
               std::isfinite(surface_margin) && surface_margin >= 0.0 && surface_margin <= 2.0;
    }
};
struct CameraSweep {
    Vec3 from{};
    Vec3 to{};
    double radius = 0.2;
};
struct CameraSweepResult {
    // Fraction along swept volume's path before its first obstruction.
    // 1 = clear; 0 = no travel. Provider must report initial overlaps.
    double clear_fraction = 1.0;
    bool start_blocked = false;
};

// Read-only world query; a missing result means the provider cannot
// guarantee clearance. Must ignore the player's own collision body.
using CameraSweepProvider =
    std::function<std::optional<CameraSweepResult>(const CameraSweep&)>;

// Native first-person eye placement remains the character provider's
// responsibility. Third-person uses a sphere sweep, not a point ray.
// Reject invalid or unavailable sweep results instead of clipping blindly.
[[nodiscard]] inline bool resolve_camera_clearance(
    const ControllerState& controller, const ControllerTuning& tuning,
    const CameraClearanceTuning& clearance, Vec3 foot_position,
    const CameraSweepProvider& provider, CameraIntent& out) noexcept {
    if (!clearance.valid()) return false;
    CameraIntent desired{};
    if (!camera_intent(controller,tuning,foot_position,desired)) return false;
    if (controller.view == ViewMode::FirstPerson) {
        out = desired;
        return true;
    }
    const Vec3 pivot{foot_position.x,foot_position.y+tuning.eye_height,foot_position.z};
    const Vec3 delta{desired.position.x-pivot.x,desired.position.y-pivot.y,
                     desired.position.z-pivot.z};
    const double distance = std::hypot(delta.x,delta.y,delta.z);
    if (!std::isfinite(distance)) return false;
    // No offset was requested; this is the same eye placement as first person.
    if (distance == 0.0) {
        out = desired;
        return true;
    }
    if (!provider) return false;
    try {
        const auto result = provider(CameraSweep{pivot,desired.position,clearance.radius});
        if (!result || result->start_blocked ||
            !std::isfinite(result->clear_fraction) ||
            result->clear_fraction < 0.0 || result->clear_fraction > 1.0) return false;
        if (result->clear_fraction < 1.0) {
            const double safe_distance = (std::max)(
                0.0, distance*result->clear_fraction-clearance.surface_margin);
            const double fraction = safe_distance/distance;
            desired.position = {pivot.x+delta.x*fraction,pivot.y+delta.y*fraction,
                                pivot.z+delta.z*fraction};
        }
    } catch (...) {
        return false;
    }
    if (!finite(desired.position)) return false;
    out = desired;
    return true;
}

// Provider queries must remain read-only; the host commits state only after
// this succeeds. A failed camera query also rolls back the controller/body
// candidate so no input edge or motion is consumed by the failed update.
[[nodiscard]] inline bool advance_player_with_camera(
    PlayerState& state, const ControllerTuning& tuning, const CharacterShape& shape,
    const ControllerInput& input, double seconds, const MovementProvider& movement,
    const CameraClearanceTuning& clearance, const CameraSweepProvider& sweep,
    PlayerFrame& frame) noexcept {
    PlayerState candidate=state;
    PlayerFrame next{};
    if (!advance_player(candidate,tuning,shape,input,seconds,movement,next))
        return false;
    if (!resolve_camera_clearance(candidate.controller,tuning,clearance,
                                  candidate.body.foot_position,sweep,next.ideal_camera))
        return false;
    state=candidate;
    frame=next;
    return true;
}

} // namespace mtb::fps
