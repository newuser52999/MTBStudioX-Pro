// Copyright (c) 2026 MTBSTUDIOX - MTBSTUDIOX PRO. All rights reserved.
#pragma once
#include <algorithm>
#include <cmath>
#include <optional>

namespace mtb::audio {
struct SpatialPoint { double x{}, y{}, z{}; };
struct SpatialStereo {
    float left{}, right{}, mixer_gain{}, mixer_pan{};
};
// Metres; bounded inputs avoid overflow and undefined acoustic parameters.
// Equal-power lateral projection and inverse-distance attenuation; not HRTF.
// Reference: https://www.w3.org/TR/2021/REC-webaudio-20210617/ (math only).
[[nodiscard]] inline std::optional<SpatialStereo> spatial_stereo(
    SpatialPoint listener, SpatialPoint source, SpatialPoint right_axis,
    double reference = 1.0, double rolloff = 1.0, double max_distance = 10000.0,
    double gain = 1.0) noexcept {
    const auto bounded = [](double x, double max) {
        return std::isfinite(x) && std::abs(x) <= max;
    };
    const auto point_ok = [&](SpatialPoint p) {
        return bounded(p.x, 1e9) && bounded(p.y, 1e9) && bounded(p.z, 1e9);
    };
    if (!point_ok(listener) || !point_ok(source) || !point_ok(right_axis) ||
        !bounded(reference, 1e9) || reference < 1e-6 ||
        !bounded(max_distance, 1e9) || max_distance < reference ||
        !bounded(rolloff, 100.0) || rolloff < 0.0 ||
        !bounded(gain, 4.0) || gain < 0.0) return std::nullopt;
    const double axis_length = std::hypot(right_axis.x, right_axis.y, right_axis.z);
    if (axis_length < 1e-12) return std::nullopt;
    const SpatialPoint d{source.x-listener.x, source.y-listener.y, source.z-listener.z};
    const double distance = std::hypot(d.x,d.y,d.z);
    double left_factor = std::sqrt(0.5), right_factor = left_factor;
    const double scale = (std::max)({std::abs(d.x),std::abs(d.y),std::abs(d.z)});
    if (scale > 0.0) {
        // Normalize scaled components before forming a norm: a rounded
        // subnormal distance is not a reliable divisor for direction.
        const auto unit = [](SpatialPoint v, double m) {
            v = {v.x/m,v.y/m,v.z/m};
            const double length = std::hypot(v.x,v.y,v.z);
            return SpatialPoint{v.x/length,v.y/length,v.z/length};
        };
        const auto u = unit(d,scale);
        const auto v = unit(right_axis,(std::max)({std::abs(right_axis.x),
                                                  std::abs(right_axis.y),std::abs(right_axis.z)}));
        // For unit vectors, |u +/- v|/2 = sqrt((1 +/- dot(u,v))/2).
        // Chord lengths avoid cancellation when the source is near either pole.
        left_factor = (std::min)(1.0,0.5*std::hypot(u.x-v.x,u.y-v.y,u.z-v.z));
        right_factor = (std::min)(1.0,0.5*std::hypot(u.x+v.x,u.y+v.y,u.z+v.z));
    }
    const double clamped_distance = std::clamp(distance, reference, max_distance);
    const double amplitude = gain*reference/(reference+rolloff*(clamped_distance-reference));
    const double l = amplitude*left_factor;
    const double r = amplitude*right_factor;
    // Existing AudioMixer uses linear balance. Encode equal-power channel gains
    // in real arithmetic for mono clips on stereo output; float pan can round
    // a very weak channel to zero. Direct channel gains retain that precision.
    const double peak = (std::max)(l,r);
    const double pan = peak > 0.0 ? (r-l)/peak : 0.0;
    return SpatialStereo{static_cast<float>(l),static_cast<float>(r),
                         static_cast<float>(peak),static_cast<float>(pan)};
}
} // namespace mtb::audio
