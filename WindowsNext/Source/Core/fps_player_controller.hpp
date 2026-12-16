#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace mtb::fps {

// Right-handed controller coordinates: +Y up, +Z forward at yaw zero.
// The world/provider owns position, collision, gravity and vertical motion.
struct Vec3 {
    double x = 0.0, y = 0.0, z = 0.0;
};
enum class ViewMode : std::uint8_t { FirstPerson, ThirdPerson };

struct ControllerTuning {
    double walk_speed = 4.0;
    double sprint_speed = 6.0;
    double stick_yaw_rate = 180.0;
    double stick_pitch_rate = 120.0;
    double mouse_degrees_per_unit = 0.12;
    double pitch_limit = 85.0;
    double eye_height = 1.65;
    double third_person_distance = 3.0;
    double fov_degrees = 75.0;

    [[nodiscard]] bool valid() const noexcept {
        const auto between = [](double value, double lo, double hi) {
            return std::isfinite(value) && value >= lo && value <= hi;
        };
        return between(walk_speed, 0.0, 100.0) &&
               between(sprint_speed, walk_speed, 100.0) &&
               between(stick_yaw_rate, 0.0, 1000.0) &&
               between(stick_pitch_rate, 0.0, 1000.0) &&
               between(mouse_degrees_per_unit, 0.0, 10.0) &&
               between(pitch_limit, 1.0, 89.0) &&
               between(eye_height, 0.1, 10.0) &&
               between(third_person_distance, 0.0, 30.0) &&
               between(fov_degrees, 30.0, 120.0);
    }
};

struct ControllerInput {
    double move_right = 0.0, move_forward = 0.0;
    double stick_look_right = 0.0, stick_look_up = 0.0;
    // Mouse deltas are per update, not rates. Positive values look right/up.
    double mouse_right = 0.0, mouse_up = 0.0;
    bool sprint = false;
    bool jump = false;
};

struct ControllerState {
    double yaw_degrees = 0.0;
    double pitch_degrees = 0.0;
    ViewMode view = ViewMode::FirstPerson;
    bool previous_jump = false;
};
struct MotionIntent {
    Vec3 horizontal_velocity{};
    bool jump_pressed = false;
};
struct CameraIntent {
    Vec3 position{};
    Vec3 forward{};
    double fov_degrees = 75.0;
};

[[nodiscard]] inline bool valid_view(ViewMode view) noexcept {
    return view == ViewMode::FirstPerson || view == ViewMode::ThirdPerson;
}
[[nodiscard]] inline bool finite(Vec3 v) noexcept {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}
[[nodiscard]] inline double radians(double degrees) noexcept {
    return degrees * 0.01745329251994329577;
}

// Produces an intent, not a collision result. Invalid input is transactional:
// neither controller state nor output is modified on failure.
[[nodiscard]] inline bool update_controller(
    ControllerState& state, const ControllerTuning& tuning,
    const ControllerInput& input, double seconds, MotionIntent& out) noexcept {
    if (!tuning.valid() || !valid_view(state.view) ||
        !std::isfinite(state.yaw_degrees) || !std::isfinite(state.pitch_degrees) ||
        !std::isfinite(seconds) || seconds <= 0.0 || seconds > 0.25 ||
        !std::isfinite(input.move_right) || !std::isfinite(input.move_forward) ||
        !std::isfinite(input.stick_look_right) || !std::isfinite(input.stick_look_up) ||
        !std::isfinite(input.mouse_right) || !std::isfinite(input.mouse_up)) return false;
    const auto axis = [](double value) { return std::clamp(value, -1.0, 1.0); };
    // Guard implausibly large device deltas before multiplication.
    if (std::abs(input.mouse_right) > 100000.0 || std::abs(input.mouse_up) > 100000.0)
        return false;

    ControllerState next = state;
    next.yaw_degrees = std::remainder(
        std::remainder(state.yaw_degrees, 360.0) +
        axis(input.stick_look_right) * tuning.stick_yaw_rate * seconds +
        input.mouse_right * tuning.mouse_degrees_per_unit, 360.0);
    next.pitch_degrees = std::clamp(
        std::clamp(state.pitch_degrees, -tuning.pitch_limit, tuning.pitch_limit) +
        axis(input.stick_look_up) * tuning.stick_pitch_rate * seconds +
        input.mouse_up * tuning.mouse_degrees_per_unit,
        -tuning.pitch_limit, tuning.pitch_limit);
    const double yaw = radians(next.yaw_degrees);
    double right = axis(input.move_right);
    double forward = axis(input.move_forward);
    const double scale = (std::max)(1.0, std::hypot(right, forward));
    right /= scale;
    forward /= scale;
    const double speed = input.sprint ? tuning.sprint_speed : tuning.walk_speed;
    MotionIntent intent;
    intent.horizontal_velocity = {
        speed * (right * std::cos(yaw) + forward * std::sin(yaw)),
        0.0,
        speed * (-right * std::sin(yaw) + forward * std::cos(yaw))};
    intent.jump_pressed = input.jump && !next.previous_jump;
    next.previous_jump = input.jump;
    state = next;
    out = intent;
    return true;
}

// Resolve after the physics world supplies its final player foot position.
// Third-person output is an ideal camera location; the renderer/world must
// perform obstruction checks before using it.
[[nodiscard]] inline bool camera_intent(
    const ControllerState& state, const ControllerTuning& tuning,
    Vec3 foot_position, CameraIntent& out) noexcept {
    if (!tuning.valid() || !valid_view(state.view) || !finite(foot_position) ||
        !std::isfinite(state.yaw_degrees) || !std::isfinite(state.pitch_degrees))
        return false;
    const double yaw = radians(std::remainder(state.yaw_degrees, 360.0));
    const double pitch = radians(std::clamp(
        state.pitch_degrees, -tuning.pitch_limit, tuning.pitch_limit));
    CameraIntent next;
    next.forward = {std::sin(yaw) * std::cos(pitch), std::sin(pitch),
                    std::cos(yaw) * std::cos(pitch)};
    next.position = {foot_position.x, foot_position.y + tuning.eye_height, foot_position.z};
    if (state.view == ViewMode::ThirdPerson) {
        next.position.x -= next.forward.x * tuning.third_person_distance;
        next.position.y -= next.forward.y * tuning.third_person_distance;
        next.position.z -= next.forward.z * tuning.third_person_distance;
    }
    next.fov_degrees = tuning.fov_degrees;
    if (!finite(next.position) || !finite(next.forward)) return false;
    out = next;
    return true;
}

} // namespace mtb::fps
