// Copyright (c) 2026 MTBSTUDIOX - MTBSTUDIOX PRO. All rights reserved.
#pragma once
#include "spatial_audio_stereo.hpp"
#include <array>
#include <cstddef>
#include <span>

namespace mtb::audio {
// Caller supplies acoustic proxy boxes in metres, not render mesh bounds.
// Exclude source/listener bodies at the caller. No physics ownership or allocation.
struct AcousticBox {
    SpatialPoint lower{}, upper{};
    double opacity{1.0};
};
inline constexpr std::size_t max_acoustic_boxes = 4096;
// Strongest single blocker wins, avoiding duplicate/overlapping proxy double-counting.
// depth_for_full is an artistic calibration, not a material transmission model.
// Returns nullopt for invalid input; callers retain their last valid filter target.
[[nodiscard]] inline std::optional<double> spatial_box_obstruction(
    SpatialPoint listener, SpatialPoint source, std::span<const AcousticBox> boxes,
    double depth_for_full = 1.0) noexcept {
    const auto valid_point = [](SpatialPoint p) {
        return std::isfinite(p.x) && std::abs(p.x)<=1e9 &&
               std::isfinite(p.y) && std::abs(p.y)<=1e9 &&
               std::isfinite(p.z) && std::abs(p.z)<=1e9;
    };
    if (!valid_point(listener) || !valid_point(source) ||
        !std::isfinite(depth_for_full) || depth_for_full<1e-6 || depth_for_full>1e9 ||
        boxes.size()>max_acoustic_boxes) return std::nullopt;
    const std::array<double,3> a{listener.x,listener.y,listener.z};
    const std::array<double,3> b{source.x,source.y,source.z};
    const double distance=std::hypot(b[0]-a[0],b[1]-a[1],b[2]-a[2]);
    double result=0;
    for (const auto& box: boxes) {
        if (!valid_point(box.lower) || !valid_point(box.upper) ||
            box.lower.x>=box.upper.x || box.lower.y>=box.upper.y || box.lower.z>=box.upper.z ||
            !std::isfinite(box.opacity) || box.opacity<0 || box.opacity>1) return std::nullopt;
        if (distance==0 || box.opacity==0 || result==1) continue;
        const std::array<double,3> lo{box.lower.x,box.lower.y,box.lower.z};
        const std::array<double,3> hi{box.upper.x,box.upper.y,box.upper.z};
        double enter=0, leave=1;
        // Slab interval clipping over a finite segment. Only divide when a
        // plane lies strictly between endpoints, so even tiny deltas are safe.
        // Boundary-only contact contributes no material thickness.
        for (std::size_t k=0;k<3;++k) {
            if ((a[k]<=lo[k] && b[k]<=lo[k]) || (a[k]>=hi[k] && b[k]>=hi[k])) {
                leave=enter; break;
            }
            if (a[k]<b[k]) {
                if (a[k]<lo[k]) enter=(std::max)(enter,(lo[k]-a[k])/(b[k]-a[k]));
                if (b[k]>hi[k]) leave=(std::min)(leave,(hi[k]-a[k])/(b[k]-a[k]));
            } else if (a[k]>b[k]) {
                if (a[k]>hi[k]) enter=(std::max)(enter,(a[k]-hi[k])/(a[k]-b[k]));
                if (b[k]<lo[k]) leave=(std::min)(leave,(a[k]-lo[k])/(a[k]-b[k]));
            }
            if (leave<=enter) break;
        }
        if (leave>enter) {
            const double depth=distance*(leave-enter);
            result=(std::max)(result,box.opacity*(std::min)(1.0,depth/depth_for_full));
        }
    }
    return result;
}
} // namespace mtb::audio
