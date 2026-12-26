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
    double lateral = 0.0;
    if (distance > 0.0) {
        lateral = std::clamp((d.x/distance)*(right_axis.x/axis_length) +
                             (d.y/distance)*(right_axis.y/axis_length) +
                             (d.z/distance)*(right_axis.z/axis_length), -1.0, 1.0);
    }
    const double clamped_distance = std::clamp(distance, reference, max_distance);
    const double amplitude = gain*reference/(reference+rolloff*(clamped_distance-reference));
    const double l = amplitude*std::sqrt((1.0-lateral)*0.5);
    const double r = amplitude*std::sqrt((1.0+lateral)*0.5);
    // Existing AudioMixer uses linear balance. Encode equal-power channel gains
    // exactly for mono clips on stereo output without a second mixing engine.
    const double peak = (std::max)(l,r);
    const double pan = peak > 0.0 ? (r-l)/peak : 0.0;
    return SpatialStereo{static_cast<float>(l),static_cast<float>(r),
                         static_cast<float>(peak),static_cast<float>(pan)};
}
} // namespace mtb::audio
