#pragma once
#include "fps_player_controller.hpp"

#include <functional>
#include <optional>

namespace mtb::fps {

// Capsule dimensions in provider-world units (metres for the default tuning).
struct CharacterShape {
    double radius = 0.35;
    double height = 1.8;
    [[nodiscard]] bool valid() const noexcept {
        return std::isfinite(radius) && std::isfinite(height) &&
               radius >= 0.05 && radius <= 5.0 &&
               height >= 2.0 * radius && height <= 10.0;
    }
};

struct BodyState {
    Vec3 foot_position{};
    Vec3 velocity{};
    bool grounded = false;
    [[nodiscard]] bool valid() const noexcept {
        return finite(foot_position) && finite(velocity);
    }
};

struct PlayerState {
    ControllerState controller{};
    BodyState body{};
};

struct MovementQuery {
    BodyState previous{};
    CharacterShape shape{};
    MotionIntent intent{};
    double seconds = 0.0;
};

// Query-only contract: inspect the existing world and return the resolved
// body state, or nullopt on failure. The callback must not advance or mutate
// the shared world; the host publishes the successful body state separately.
// Gravity, contacts, permissible jumps and obstacle response belong to the
// provider. No collision-free fallback is applied.
using MovementProvider = std::function<std::optional<BodyState>(const MovementQuery&)>;

struct PlayerFrame {
    MotionIntent requested_motion{};
    CameraIntent ideal_camera{};
};

// Compose controller input, provider resolution and camera derivation.
// Any rejected request, exception, or invalid provider output leaves both
// state and frame unchanged. External side effects are outside this
// guarantee; providers must honour the query-only contract above.
[[nodiscard]] inline bool advance_player(
    PlayerState& state, const ControllerTuning& tuning,
    const CharacterShape& shape, const ControllerInput& input,
    double seconds, const MovementProvider& provider, PlayerFrame& frame) noexcept {
    if (!provider || !shape.valid() || !state.body.valid() ||
        !tuning.valid() || tuning.eye_height > shape.height) return false;

    PlayerState candidate = state;
    PlayerFrame next_frame{};
    if (!update_controller(candidate.controller, tuning, input, seconds,
                           next_frame.requested_motion)) return false;

    const MovementQuery request{state.body, shape, next_frame.requested_motion, seconds};
    try {
        const auto resolved = provider(request);
        if (!resolved || !resolved->valid()) return false;
        candidate.body = *resolved;
    } catch (...) {
        return false;
    }

    if (!camera_intent(candidate.controller, tuning, candidate.body.foot_position,
                       next_frame.ideal_camera)) return false;
    state = candidate;
    frame = next_frame;
    return true;
}

} // namespace mtb::fps
