// Copyright (c) 2026 MTBSTUDIOX - MTBSTUDIOX PRO. All rights reserved.
#pragma once
#include "spatial_audio_stereo.hpp"
#include <cstdint>

namespace mtb::audio {
// Positions in metres; velocities in metres/second, relative to the medium.
// Classical longitudinal Doppler math, OpenAL 1.1 section 3.5.2 (reference only).
// Game safety policy: cap radial speeds at 90% of sound speed and pitch to
// [0.25, 4]. This is not a physical supersonic or shock-wave simulation.
[[nodiscard]] inline std::optional<double> spatial_doppler_ratio(
    SpatialPoint listener, SpatialPoint source, SpatialPoint listener_velocity,
    SpatialPoint source_velocity, double sound_speed = 343.3,
    double factor = 1.0) noexcept {
    const auto valid = [](SpatialPoint p) {
        const auto bounded = [](double x) { return std::isfinite(x) && std::abs(x) <= 1e9; };
        return bounded(p.x) && bounded(p.y) && bounded(p.z);
    };
    if (!valid(listener) || !valid(source) || !valid(listener_velocity) ||
        !valid(source_velocity) || !std::isfinite(sound_speed) || sound_speed < 1.0 ||
        sound_speed > 1e6 || !std::isfinite(factor) || factor < 0.0 || factor > 10.0)
        return std::nullopt;
    const SpatialPoint d{listener.x-source.x,listener.y-source.y,listener.z-source.z};
    const double distance = std::hypot(d.x,d.y,d.z);
    if (distance <= 1e-9 || factor == 0.0) return 1.0;
    const SpatialPoint n{d.x/distance,d.y/distance,d.z/distance};
    const auto radial = [&](SpatialPoint v) {
        return std::clamp(factor*(v.x*n.x+v.y*n.y+v.z*n.z)/sound_speed,-0.9,0.9);
    };
    return std::clamp((1.0-radial(listener_velocity))/(1.0-radial(source_velocity)),0.25,4.0);
}

struct SpatialMotion { double left{}, right{}, pitch_ratio{1.0}; };

[[nodiscard]] inline bool valid_spatial_motion(SpatialMotion v) noexcept {
    const auto gain_ok = [](double x) { return std::isfinite(x) && x >= 0.0 && x <= 4.0; };
    return gain_ok(v.left) && gain_ok(v.right) && std::isfinite(v.pitch_ratio) &&
           v.pitch_ratio >= 0.25 && v.pitch_ratio <= 4.0;
}

// One-pole control-rate smoothing, using the exact V9 tick ratio 1/120 s.
// Caller owns previous state per voice; no allocation, wall clock or hidden state.
// Zero elapsed ticks holds previous; zero time constant snaps on a nonzero tick.
// This smooths control values, not PCM. A mixer must apply the resulting pitch.
[[nodiscard]] inline std::optional<SpatialMotion> smooth_spatial_motion(
    SpatialMotion previous, SpatialMotion target, std::uint32_t elapsed_ticks,
    double time_constant_seconds = 0.03) noexcept {
    if (!valid_spatial_motion(previous) || !valid_spatial_motion(target) ||
        !std::isfinite(time_constant_seconds) || time_constant_seconds < 0.0 ||
        time_constant_seconds > 60.0) return std::nullopt;
    if (elapsed_ticks == 0) return previous;
    if (time_constant_seconds == 0.0) return target;
    const double seconds = static_cast<double>(elapsed_ticks)/120.0;
    // Avoid overflow for a positive subnormal time constant.
    const double alpha = time_constant_seconds <= seconds/40.0 ? 1.0 :
                         -std::expm1(-seconds/time_constant_seconds);
    return SpatialMotion{std::lerp(previous.left,target.left,alpha),
                         std::lerp(previous.right,target.right,alpha),
                         std::lerp(previous.pitch_ratio,target.pitch_ratio,alpha)};
}

// Reuse the existing mono-to-stereo linear balance contract after smoothing.
[[nodiscard]] inline std::optional<SpatialStereo> motion_mixer_stereo(SpatialMotion v) noexcept {
    if (!valid_spatial_motion(v)) return std::nullopt;
    const double peak = (std::max)(v.left,v.right);
    const double pan = peak > 0.0 ? (v.right-v.left)/peak : 0.0;
    return SpatialStereo{static_cast<float>(v.left),static_cast<float>(v.right),
                         static_cast<float>(peak),static_cast<float>(pan)};
}
} // namespace mtb::audio
